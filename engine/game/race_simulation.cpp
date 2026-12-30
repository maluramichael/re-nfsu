#include "game/race_simulation.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <utility>

#include "assets/chunk.h"
#include "core/file.h"
#include "game/ai_line.h"
#include "game/road_reset.h"
#include "physics/ride_rating.h"
#include "physics/slipstream.h"

namespace nfsu {
namespace {

constexpr float kNoSpeedLimit = 1e9f;  // as the strategy of the racers in the original (0x6cc98c)
constexpr float kMaxLane = 8.0f;       // m, größte Spur der KI quer zur Route (eigener Wert)

// The driver of an over-car, own choice: the line and the speeds of the fastest performance class and the skill that
// looks for its speed closest to the car.
constexpr int kFastestLine = 0;
constexpr int kBestSkill = 9;

// Outside the career every opponent is tuned to the player (0x4b4380, the fixed ratings 0x6f1dc8..0x6f1dd4 are all -1)
// and has aggression class 1 (0x4b42b6).
constexpr int kPlayersRating = -1;
constexpr int kDefaultAggression = 1;

int entry_or(const std::vector<int>& entries, size_t opponent, int otherwise) {
    return opponent < entries.size() ? entries[opponent] : otherwise;
}

// The limits of AiDriver are those of a stock car. With them an over-car is no faster and comes last. Drift tracks have
// no racing line.
bool drives_over_car(const RaceSetup& setup) {
    return setup.autodrive && setup.over_car.active() && setup.mode != DriveMode::Drift;
}

// Catch up of the split screen (0x429b10, curve 0x77a468): the power factor of the player who is behind, by the gap to
// the other player in m (negative = behind).
float catch_up_scale(float gap_m) {
    static constexpr float kCurve[4][2] = {{-600, 1.08f}, {-250, 1.03f}, {-120, 1.015f}, {-50, 1.0f}};
    if (gap_m <= kCurve[0][0]) return kCurve[0][1];
    for (int i = 1; i < 4; ++i)
        if (gap_m < kCurve[i][0])
            return kCurve[i - 1][1] +
                   (kCurve[i][1] - kCurve[i - 1][1]) * (gap_m - kCurve[i - 1][0]) / (kCurve[i][0] - kCurve[i - 1][0]);
    return kCurve[3][1];
}

// KI-Befehle auf die Fahrphysik: gleiche Lenkrichtung (beide positiv = Kurswinkel wächst = links, y links).
// Rückwärts: Mit Automatik legt Vehicle bei Stillstand und Bremse den Rückwärtsgang ein und tauscht dann
// Gas und Bremse (vehicle.cpp update_gearbox), also kommt der Gaswunsch auf die Bremse.
VehicleControls to_vehicle(const DriveControls& d) {
    VehicleControls v;
    v.steer = std::clamp(d.steer, -1.0f, 1.0f);
    v.wheel_angle = d.wheel_angle;
    v.reverse_gear = d.reverse_gear;
    if (d.reverse) {
        v.brake = d.throttle;
    } else {
        v.throttle = d.throttle;
        v.brake = d.brake;
    }
    v.automatic = true;
    return v;
}

// Every opponent draws its branches apart from the nodes it looks at (OpponentPace).
uint32_t branch_seed(uint32_t seed, size_t racer) {
    return (seed + uint32_t(racer)) * 2654435761u + 1u;
}

std::vector<std::string> remote_names(const RaceSetup& setup) {
    std::vector<std::string> names;
    names.reserve(setup.remotes.size());
    for (const RemoteEntry& e : setup.remotes) names.push_back(e.name);
    return names;
}

}  // namespace

RaceSimulation::RaceSimulation(const std::string& data_dir, const RaceSetup& setup) {
    const ChunkFile globalb = ChunkFile::load(path_join(path_join(data_dir, "Global"), "GLOBALB.BUN"));
    const std::vector<TrackInfo> tracks = load_track_infos(globalb);
    const TrackInfo* info = find_track(tracks, setup.track_id);
    if (!info)
        throw std::runtime_error("Strecke " + std::to_string(setup.track_id) +
                                 " fehlt in der Streckenliste (GLOBALB 0x34201)");
    info_ = *info;
    car_infos_ = load_car_infos(globalb);
    // Collision hulls of the cars that can be on the road.
    for (CarInfo& c : car_infos_) {
        bool drives = c.name == setup.player_car || (setup.traffic_level != 0 && !c.tuner);
        for (const std::string& name : setup.opponent_cars) drives = drives || c.name == name;
        for (const RemoteEntry& e : setup.remotes) drives = drives || c.name == e.car;
        if (drives) load_car_hull(c, data_dir);
    }
    ai_tuning_ = load_racer_ai_tuning(globalb);
    rubber_strength_ = setup.rubber_strength;
    catch_up_ = setup.catch_up;
    traffic_level_ = setup.mode == DriveMode::Drift ? 0 : setup.traffic_level;

    const ChunkFile trackb = ChunkFile::load(path_join(data_dir, info_.trackb_path()));
    track_ = load_track_data(trackb);
    collision_ = std::make_unique<TrackCollision>(TrackCollision::load(trackb));
    props_ = std::make_unique<StreetProps>(load_street_props(trackb), *collision_, setup.street_props);
    RaceConfig config = RaceConfig::for_track(info_, setup.laps, setup.reverse);
    config.knockout = setup.knockout;
    config.free_run = setup.free_run;
    config.between_games = !setup.remotes.empty();
    const bool split = !setup.second_car.empty();
    humans_ = split ? 2 : 1;
    config.knockout = setup.knockout && !split;
    config.free_run = setup.free_run && !split;
    if (setup.countdown_step) config.countdown_step = *setup.countdown_step;
    race_ = std::make_unique<Race>(track_, config, collision_.get());

    const std::vector<std::string> cars = race_cars(setup);
    // Drag: vier Startplätze, Spieler und Gegner werden darauf verteilt (game/drag_race).
    const bool dragging = setup.mode == DriveMode::Drag;
    if (dragging) {
        DragSettings d;
        d.difficulty = setup.difficulty;
        d.career = setup.career;
        d.pedal_limit_row = setup.career ? setup.career_pedal_limit_row : setup.difficulty;
        d.seed = setup.seed;
        drag_ = std::make_unique<DragRace>(trackb, race_->route(), *collision_, ai_tuning_, d);
        drag_->set_props(props_->obstacles());
    }
    const std::vector<StartPose> marks = race_->grid(dragging ? kDragPlaces : int(cars.size()));
    std::vector<StartPose> grid;
    grid.reserve(cars.size());
    for (const int slot : grid_slots(setup, int(cars.size()))) grid.push_back(marks.at(size_t(slot)));
    uint32_t skill_seed = setup.seed;
    for (size_t k = 0; k < cars.size(); ++k) {
        const RemoteEntry* other = config.between_games && k > 0 ? &setup.remotes[k - 1] : nullptr;
        const bool local = this->human(k);  // drives at this screen
        const bool human = local || other;
        race_->add_racer(!human ? cars[k] : split && k == 1 ? "Spieler 2" : "Spieler", human);
        SimRacer r;
        r.car = cars[k];
        r.skill = !human && k - 1 < setup.opponent_skills.size() ? setup.opponent_skills[k - 1] : setup.ai_skill;
        if (!human && setup.roll_skills && k - 1 >= setup.opponent_skills.size())
            r.skill = ai_tuning_.rolled_skill(setup.difficulty, next_random(skill_seed));
        const CarInfo& stock = find_car_info(car_infos_, cars[k]);
        UpgradeSpec spec = setup.upgrades ? *setup.upgrades : UpgradeSpec::all(setup.tune);
        if (other) spec = other->upgrades;
        if (local && k == 1 && setup.second_upgrades) spec = *setup.second_upgrades;
        // SpawnOpponents 0x4b4040: tune the opponent to the player's rating or to its own fixed one.
        const int rating = human ? kPlayersRating : entry_or(setup.opponent_ratings, k - 1, kPlayersRating);
        if (!human)
            spec = rating < 0 ? match_player_rating(stock, spec, racers_[0].vehicle->performance_measure(), setup.mode)
                              : match_fixed_rating(stock, rating, spec.level[4], setup.mode);
        r.upgrades = spec;
        bool tuned = false;
        for (const int l : spec.level) tuned = tuned || l > 0;
        for (const bool j : spec.junkman) tuned = tuned || j;
        const bool rebuild = tuned || setup.mode == DriveMode::Drift;
        r.vehicle = std::make_unique<Vehicle>(rebuild ? upgraded(stock, spec, setup.mode) : stock, *collision_);
        r.vehicle->set_mode(setup.mode, setup.difficulty);
        r.vehicle->set_human_driver(human);
        if (!human && rating < 0) r.vehicle->set_performance_class(racers_[0].vehicle->performance_class());
        if (local) r.vehicle->set_stability_control(setup.stability_control);
        r.vehicle->reset(grid[k].position, grid[k].heading);
        // Entwicklerschalter Über-Auto: nur das Spielerauto.
        if (k == 0) r.vehicle->set_boost(setup.over_car.power, setup.over_car.grip);
        const bool computer_drives = !human || (local && setup.autodrive);
        if (drag_) drag_->add(*r.vehicle, computer_drives, r.skill);  // statt AiDriver
        const bool line_pilot = k == 0 && setup.autodrive && setup.time_trial && info_.open;
        if (line_pilot) {
            const Route& route = race_->route();
            const float to = race_->boundaries()[size_t(race_->finish_index())] * 0.01f * route.length();
            r.pilot =
                std::make_unique<LineDriver>(build_racing_line(route, *collision_, track_.zones, grid[k].position,
                                                               route.project(grid[k].position).distance, to + 100.0f,
                                                               measure_line_settings(r.vehicle->info())),
                                             *collision_, track_.zones, setup.reverse, to);
            r.pilot->avoid(props_->obstacles());
        } else if (!drag_ && computer_drives) {
            AiSettings s;
            // Eigene Regel: Jeder fährt auf der Spur seines Startplatzes (Abstand quer zur Route). Mit festen +1,5 m
            // und -1,5 m teilten sich je zwei Gegner eine Spur, das Spielerauto mit autodrive lag 1,5 m daneben. Nach
            // LOS fuhren die Nachbarn zusammen und schoben sich, auf TRACKB1106 drehte sich das Spielerauto bei
            // 80 km/h und wurde zurückgesetzt (Karte 3508). Die Grenze fängt Startplätze weit neben der Route ab.
            s.lane_offset = std::clamp(race_->route().project(grid[k].position).lateral, -kMaxLane, kMaxLane);
            // Eigene Werte für das Physikauto: Der Wechsel in den Rückwärtsgang dauert (Kupplung, Automatik),
            // 1,3 s aus ai_stuck.md reichen dann nicht zum Freikommen.
            s.recover_time = 2.5f;
            s.stuck_time = 1.0f;
            s.recover_cooldown = 4.0f;
            if (!human || (k == 0 && drives_over_car(setup))) s.max_speed = kNoSpeedLimit;
            if (!human) {
                s.aggression = entry_or(setup.opponent_aggression, k - 1, kDefaultAggression);
                s.attention = ai_tuning_.attention(r.skill);
                s.seed = branch_seed(setup.seed, k + grid.size());
            }
            r.ai = std::make_unique<AiDriver>(race_->route(), s, &track_);
            r.ai->set_visibility(ai_wall_sight(*collision_));
            if (!human) r.ai->set_rivals(&rivals_, k);
        }
        if (other) {
            r.name = other->name;
            r.remote = std::make_unique<RemoteCar>();
        }
        racers_.push_back(std::move(r));
    }
    build_ai_line(grid);
    roads_ = load_road_network(trackb);
    race_->set_roads(&roads_);
    set_opponent_pace(setup.seed);
    if (drives_over_car(setup) && racers_[0].ai) follow_racing_line(0, kFastestLine, kBestSkill, setup.seed);
    lap_times_ = LapTimeTable(roads_, *race_, racers_[0].vehicle->performance_class());
    for (size_t p = 0; setup.mode == DriveMode::Drift && p < humans_; ++p) {
        const Vehicle& me = *racers_[p].vehicle;
        // Split screen: the two players score against each other, without the computer's scores.
        drift_[p] = std::make_unique<DriftScoring>(
            load_style_item(globalb, 0), ai_tuning_, me.performance_class(), me.performance_measure(), setup.difficulty,
            track_.zones, setup.reverse ? 1 : 0, split ? std::vector<std::string>() : setup.opponent_cars,
            uint32_t(setup.track_id), setup.opponent_skills, setup.drift_factor);
        if (config.between_games) drift_[p]->set_players(remote_names(setup));
    }
    // Verkehr (0x4b3ac0). Der Prüffahrer der Zeitfahrten plant seine Fahrt im Voraus und sieht ihn nicht, mit ihm
    // fährt keiner (eigene Regel der Prüfhilfe).
    const bool planned =
        std::any_of(racers_.begin(), racers_.end(), [](const SimRacer& r) { return r.pilot != nullptr; });
    if (traffic_level_ > 0 && setup.traffic_cars && !planned) {
        TrafficSetup t;
        t.level = traffic_level_;
        t.reverse = setup.reverse;
        t.seed = setup.seed;
        t.street_rules = !dragging;
        if (dragging) t.hit_mover = Mover::Full;
        t.start_distance = race_->route().project(grid[0].position).distance;
        std::vector<TrafficRacer> start = racer_view();
        for (TrafficRacer& r : start) r.route_distance = race_->route().project(r.position).distance;
        traffic_ =
            std::make_unique<Traffic>(roads_, track_.zones, info_, race_->route(), *collision_,
                                      traffic_kinds(load_car_types(globalb), setup.track_id), car_infos_, t, start);
        // Die eigenen Gegner weichen ihm aus (Straße: Boden nahe der Autohöhe, keine Wand).
        for (const SimRacer& r : racers_)
            if (r.ai) r.ai->set_obstacles(&obstacles_, ai_road_probe(*collision_));
    }
    train_ = load_train_of_track(data_dir, trackb, race_->route());
    plane_ = load_plane_of_track(data_dir, trackb);
    if (drag_ && (traffic_ || train_)) drag_->set_traffic(&forecasts_);
    setup_style(globalb, setup);
    race_->start();
}

// The player's car with -autodrive keeps the own corner limit of AiDriver, unless it is an over-car.
void RaceSimulation::set_opponent_pace(uint32_t seed) {
    for (size_t k = humans_; k < racers_.size(); ++k)
        if (racers_[k].ai) follow_racing_line(k, racers_[k].vehicle->performance_class(), racers_[k].skill, seed);
}

// Drives racer k on a racing line of the track (0 fastest to 3), at the speeds the track gives for it.
void RaceSimulation::follow_racing_line(size_t k, int line, int skill, uint32_t seed) {
    SimRacer& r = racers_[k];
    r.pace = std::make_unique<RoadPace>(roads_, race_->route(), line);
    const OpponentCar car{line, r.vehicle->info().dimensions.y * 0.5f};
    const BranchChooser branches(ai_tuning_.shortcut_chance(skill), branch_seed(seed, k));
    r.ai->follow_roads(OpponentPath(roads_, race_->route(), car, branches), line);
    r.ai->set_pace(OpponentPace(*r.pace, ai_tuning_, skill, seed + uint32_t(k)));
}

// Eigene Regel (Karten 3514, 3522): eine fahrbare Linie für alle KI-Autos des Rennens ab dem hintersten Startplatz
// (game/ai_line).
void RaceSimulation::build_ai_line(const std::vector<StartPose>& grid) {
    const Route& route = race_->route();
    size_t rear = racers_.size();
    float rear_d = 0;
    std::vector<float> start_d(racers_.size(), 0.0f);
    for (size_t k = 0; k < racers_.size(); ++k) {
        start_d[k] = route.project(grid[k].position).distance;
        if (!racers_[k].ai) continue;
        if (rear == racers_.size() || route.wrap_distance(start_d[k], rear_d) < 0) rear = k, rear_d = start_d[k];
    }
    if (rear == racers_.size()) return;
    const RacingLine corridor = build_ai_corridor(route, *collision_, track_.zones, grid[rear].position, rear_d);
    const AiDriver::GroundAt free_at = ai_ground_probe(*collision_);
    for (size_t k = 0; k < racers_.size(); ++k)
        if (racers_[k].ai) racers_[k].ai->follow_line(corridor, start_d[k], free_at);
}

// KI-Autos mit eigener Linie setzt das Zurücksetzen auf diese Linie bei ihrer Strecke plus ahead, sonst wie 0x4314a0
// ohne Pfad auf den nächsten Routenknoten mit Boden. Der Knoten wiederholte sich: Auf 1006 hat Knoten 5 (309 m)
// keinen Boden, jedes Auto, das bei 250 bis 275 m hängen blieb, landete wieder auf Knoten 4 (237 m) davor, und das
// bis zu 68-mal in einem Rennen (ebenso 1008 Knoten 5 und 6).
bool RaceSimulation::reset_racer(size_t i, const VehicleState& state, float ahead) {
    const AiDriver* ai = racers_[i].ai.get();
    if (!ai || !ai->has_line()) {
        if (ahead == 0) return race_->request_reset(int(i), state);
        const RouteSample to = race_->route().smooth_at(race_->racer(i).sample.distance + ahead);
        const Vec3 p = {to.point.x, to.point.y, state.position.z};
        return race_->request_reset_to(int(i), race_->reset_pose({p, to.distance}));
    }
    StartPose pose;
    ai->line_pose(race_->racer(i).sample.distance + ahead, pose.position, pose.heading);
    return race_->request_reset_to(int(i), pose);
}

bool RaceSimulation::fell_out(const Vehicle& car) const {
    if (car.velocity().z >= -kFallSpeed || car.wheels_on_ground() != 0) return false;
    GroundHit road;
    return !collision_->query(car.position(), road) || car.position().z - road.height > kLandingHeight;
}

std::vector<TrafficRacer> RaceSimulation::racer_view() const {
    std::vector<TrafficRacer> out;
    for (size_t i = 0; i < racers_.size(); ++i) {
        if (out_of_race(i)) continue;  // [0] ist der Spieler und scheidet nie aus der Liste
        const Vehicle& v = *racers_[i].vehicle;
        TrafficRacer r;
        r.position = v.position();
        r.velocity = v.velocity();
        r.route_distance = race_->racer(i).sample.distance;
        r.half_length = v.info().dimensions.x * 0.5f;
        r.half_width = v.info().dimensions.y * 0.5f;
        r.wrong_way = race_->racer(i).wrong_way;
        out.push_back(r);
    }
    return out;
}

// Verkehr bewegen, dann Stöße Rennauto gegen Verkehr.
void RaceSimulation::step_traffic(bool running) {
    traffic_->step(static_cast<float>(step_), racer_view(), running);
    for (size_t i = 0; i < racers_.size(); ++i) {
        if (out_of_race(i)) continue;
        float j = 0;
        if (!traffic_->collide(*racers_[i].vehicle, human(i) ? HitBy::Player : HitBy::Opponent, &j)) continue;
        ++traffic_contacts_;
        if (drag_ && running && can_crash(i)) drag_->impact(i, j, CrashInto::Car);
        if (human(i)) {
            player_impact_[i] = (std::max)(player_impact_[i], j);
            if (i == 0) step_traffic_hit_ = (std::max)(step_traffic_hit_, j);
            if (j > step_impact_[i]) step_impact_[i] = j, step_wall_[i] = false;
        }
    }
}

VehicleState RaceSimulation::state_of(size_t i) const {
    const Vehicle& v = *racers_.at(i).vehicle;
    VehicleState s;
    s.position = v.position();
    s.forward = v.forward();
    s.velocity = v.velocity();
    for (int w = 0; w < 4; ++w) s.wheel_slip[size_t(w)] = v.wheel(w).slip_speed;
    s.just_hit_wall = v.just_hit_wall();
    return s;
}

uint32_t RaceSimulation::state_hash() const {
    uint32_t hash = 2166136261u;  // FNV-1a
    const auto add = [&](float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, sizeof(bits));
        for (int shift = 0; shift < 32; shift += 8) hash = (hash ^ ((bits >> shift) & 0xffu)) * 16777619u;
    };
    add(float(race_->race_time()));
    for (size_t i = 0; i < racers_.size(); ++i) {
        const VehicleState s = state_of(i);
        for (const Vec3& v : {s.position, s.velocity, s.forward}) add(v.x), add(v.y), add(v.z);
    }
    return hash;
}

void RaceSimulation::set_player_controls(const VehicleControls& c, size_t player) {
    VehicleControls& held = player_controls_.at(player);
    const int shift = held.shift != 0 ? held.shift : c.shift;
    const bool nitrous = held.nitrous || c.nitrous;  // bis zum nächsten Physikschritt halten
    held = c;
    held.shift = shift;
    held.nitrous = nitrous;
}

void RaceSimulation::request_player_reset(size_t player) {
    if (player < humans_) race_->request_reset(int(player), state_of(player));
}

bool RaceSimulation::car_visible(size_t i) const {
    if (!out_of_race(i)) return true;
    const float t = racers_.at(i).knocked_for;
    return t < kKnockoutFade && (int(t * 60.0f) & 1) == 0;  // 0x570b90: je Bild im Wechsel
}

float RaceSimulation::resolve_walls(Vehicle& v) {
    return resolve_track_contacts(*collision_, v, contacts_, wall_contacts_);
}

// RacerAI::UpdateRubberBand 0x44bd10, every 0.3 s for each opponent (table [521]), measured against the player
// (racer 0). The engine gets car+0x404 = max(scale, 1) (0x44bff5), the target speed the raw value (ctx+0x4b8,
// 0x44c550).
void RaceSimulation::update_rubber_band(size_t i) {
    SimRacer& r = racers_[i];
    r.rubber_timer += static_cast<float>(step_);
    if (r.rubber_timer <= ai_tuning_.period()) return;
    r.rubber_timer = 0;
    if (!catch_up_) return;
    const RacerStatus& ai = race_->racer(i);
    const RacerStatus& player = race_->racer(0);
    RubberBandInput in;
    in.skill = r.skill;
    in.strength = rubber_strength_;
    in.race_seconds = float(race_->race_time());
    in.gap_m = (ai.progress - player.progress) * race_->route().length();
    in.speed_ai = r.vehicle->speed();
    in.speed_player = racers_[0].vehicle->speed();
    in.place_ai = ai.position;
    in.place_player = player.position;
    in.laps = race_->config().laps;
    in.open_route = race_->config().open;
    in.traffic_level = traffic_level_;
    const float scale = rubber_band_scale(ai_tuning_, in);
    r.vehicle->set_power_scale((std::max)(scale, 1.0f));
    if (r.ai) r.ai->set_pace_scale(scale);
}

// 0x429b10: only with two players, per frame, never for the computer.
void RaceSimulation::update_catch_up() {
    if (humans_ != 2 || !catch_up_ || drag_ || drift_[0]) return;
    for (size_t i = 0; i < humans_; ++i) {
        const float gap = (race_->racer(i).progress - race_->racer(1 - i).progress) * race_->route().length();
        racers_[i].vehicle->set_power_scale(catch_up_scale(gap));
    }
}

// Race step 0x420b40: slipstream of every racer (0x426450), other racers and traffic both count. All cars use the state
// at the start of the step. The original moves the opponents before the player, who so sees them one step further.
void RaceSimulation::update_slipstream() {
    std::vector<SlipstreamSource> sources;
    std::vector<size_t> racers;
    for (size_t i = 0; i < racers_.size(); ++i) {
        if (out_of_race(i)) continue;
        const Vehicle& v = *racers_[i].vehicle;
        sources.push_back({v.center_of_mass(), v.velocity()});
        racers.push_back(i);
    }
    for (size_t k = 0; traffic_ && k < traffic_->size(); ++k) {
        if (!traffic_->visible(k)) continue;
        const Vehicle& v = *traffic_->car(k).vehicle;
        sources.push_back({v.center_of_mass(), v.velocity()});
    }
    for (size_t n = 0; n < racers.size(); ++n) racers_[racers[n]].vehicle->set_slipstream(slipstream(n, sources));
}

namespace {

// 0x44e950: the grip of both axles on the weight and half of the downforce, m/s².
float full_braking(const CarInfo& car, float speed) {
    constexpr float kGravity = 9.8f;  // 0x7000ac
    const float downforce = 0.5f * (car.aero[0] + car.aero[1]) * std::fabs(speed);
    const float grip = 0.5f * (car.front_tire.static_friction + car.rear_tire.static_friction);
    return grip * (kGravity * car.mass + downforce) / car.mass;
}

}  // namespace

bool RaceSimulation::backs_out(size_t i) const {
    constexpr float kBackingSpeed = 2.0f;  // m/s (0x6ccc00)
    const AiDriver* ai = racers_[i].ai.get();
    if (!ai || human(i)) return false;
    const OpponentAction action = ai->action();
    const Vehicle& v = *racers_[i].vehicle;
    return (action == OpponentAction::GetUnstuck || action == OpponentAction::Accident) && v.speed() >= kBackingSpeed &&
           dot(v.velocity(), v.forward()) < 0;
}

// What the opponents see of each other and of the player (AiDriver::set_rivals), one entry per racer.
void RaceSimulation::update_rivals() {
    const std::vector<RoadRacer> before = std::exchange(rivals_, std::vector<RoadRacer>(racers_.size()));
    for (size_t i = 0; i < racers_.size(); ++i) {
        RoadRacer& r = rivals_[i];
        r.in_race = !out_of_race(i);
        if (!r.in_race) continue;
        const Vehicle& v = *racers_[i].vehicle;
        const RouteSample& s = race_->racer(i).sample;
        r.distance = s.distance;
        r.along = dot(v.velocity(), s.tangent);
        r.across = dot(v.velocity(), lateral_axis(s.tangent));
        r.braking = full_braking(v.info(), v.speed());
        r.wheels_on_ground = v.wheels_on_ground();
        r.upright = v.up().z;
        if (i < before.size()) r.touches = before[i].touches;
        r.front_touch = static_cast<float>(racers_[i].front_touch.seconds());
        r.rear_touch = static_cast<float>(racers_[i].rear_touch.seconds());
        r.accel = i < before.size() ? (r.along - before[i].along) / float(step_) : 0.0f;
        r.half_length = v.info().dimensions.x * 0.5f;
        r.half_width = v.info().dimensions.y * 0.5f;
        r.position = v.position();
        r.human = human(i);
        r.backing = backs_out(i);
    }
}

// 0x44b378: the players (also those of another game), drag races and cars that are out of the race use the full
// physics, the opponents the simple one. They start with the full one, because until the start its time never runs down
// (0x44b372).
void RaceSimulation::choose_mover(size_t i, bool running) {
    SimRacer& r = racers_[i];
    if (!running) r.mover.full_for_a_while();
    const bool full = human(i) || r.remote || drag_ || race_->racer(i).finished || out_of_race(i);
    r.mover.update(*r.vehicle, full ? Mover::Full : Mover::Mellow, static_cast<float>(step_));
}

void RaceSimulation::physics_step(bool running) {
    const auto step = static_cast<float>(step_);
    update_slipstream();
    update_catch_up();
    if (traffic_) traffic_->obstacles(obstacles_);
    forecasts_.clear();
    if (traffic_ && drag_) traffic_->forecast(forecasts_);
    if (train_ && drag_) train_->forecast(forecasts_);
    update_rivals();
    for (size_t i = 0; i < racers_.size(); ++i) {
        SimRacer& r = racers_[i];
        if (out_of_race(i)) {
            r.knocked_for += step;
            if (r.knocked_for >= kKnockoutFade) continue;  // verschwunden: keine Fahrphysik mehr
        }
        if (r.remote) r.remote->before_step(*r.vehicle, step);
        // Vor dem Start hält PhysicsMover 0x477e09 jedes Auto über den Impuls fest (Vehicle::set_pre_race); der Spieler
        // kann dabei Gas geben, der Antrieb läuft frei. Vor den Fahrern setzen: der Prüffahrer plant mit einer Kopie.
        r.vehicle->set_pre_race(!running);
        // Race::SetRaceStage 0x434b50 enables the start line for every race mode before the start.
        r.vehicle->set_start_line(!running);
        VehicleControls c;
        VehicleControls& held = player_controls_[human(i) ? i : 0];
        if (r.remote) {
            c = r.remote->controls();
        } else if (drag_) {
            c = drag_->controls(i, held, running, race_->racer(i).finished, step);
            if (human(i)) held.shift = 0, held.nitrous = false;
        } else if (r.ai) {
            c = to_vehicle(r.ai->update(state_of(i), step, running));
        } else if (r.pilot) {
            if (running) c = r.pilot->drive(*r.vehicle);
        } else {
            c = held;
            held.shift = 0;
            held.nitrous = false;
        }
        if (!running) {
            if (i == 0 && c.nitrous) step_purge_ = true;
            c.shift = 0;
            c.nitrous = false;
            if (r.ai || r.pilot) {
                // Eigene Regel für KI und Prüffahrer: im Countdown mit der Handbremse stehen. Bremse allein würde bei
                // Stillstand den Rückwärtsgang einlegen (0x461a60) und in den Freigaben von 0x477e09 rückwärts rollen.
                c.throttle = 0;
                c.brake = 0;
                c.handbrake = 1;
            }
        }
        r.last_controls = c;
        if (running && r.ai && !human(i)) update_rubber_band(i);
        // Nitrous of the AI (0x44cac0 with the waiting time 0x462b30): all four wheels on the ground (+0x3cc == 4), at
        // least second gear ([0x700784] on the street), the waiting time of the skill is over. Not rebuilt: the look
        // for a wall per contact (0x466500), 0x44cb90 and 0x44cca0 (not read) and the release on the last straight.
        // While it passes somebody only the waiting time counts (0x44f6c0).
        if (running && r.ai) {
            r.nitro_wait += step;
            const Vehicle& v = *r.vehicle;
            const bool ready = v.wheels_on_ground() == 4 && v.gear() >= 2;
            if (v.nitrous_left() > 0 && !v.nitrous_on() && (ready || r.ai->wants_nitrous()) &&
                r.nitro_wait >= ai_tuning_.nitro_wait(r.skill)) {
                c.nitrous = true;
                r.nitro_wait = 0;
            }
        }
        choose_mover(i, running);
        r.vehicle->step(c, step);
        if (i == 0 && running) player_meters_ += state_of(0).speed() * step;
        const float wall = resolve_walls(*r.vehicle);
        if (human(i) && wall > step_impact_[i]) step_impact_[i] = wall, step_wall_[i] = true;
        if (drag_) {
            const bool racing = running && can_crash(i);
            // 0x465d00: in drag it does not matter what the car ran into, the road counts as well.
            if (racing) drag_->impact(i, (std::max)(wall, r.vehicle->road_impulse()), CrashInto::Wall);
            drag_->after_step(i, racing && !race_->racer(i).finished);
        }
    }
    // Auto gegen Auto nach allen Schritten (Vehicle::collide), jedes Paar einmal.
    for (RoadRacer& r : rivals_) r.touches.clear();
    for (size_t i = 0; i < racers_.size(); ++i)
        for (size_t k = i + 1; k < racers_.size(); ++k)
            // Ausgeschiedene Gegner stoßen nicht mehr an (vermutet, sie sind nur noch ein blinkendes Bild).
            if (float j = 0;
                !out_of_race(i) && !out_of_race(k) && Vehicle::collide(*racers_[i].vehicle, *racers_[k].vehicle, &j)) {
                ++car_contacts_;
                rivals_[i].touches.push_back(k);
                rivals_[k].touches.push_back(i);
                if (drag_ && running) {
                    if (can_crash(i)) drag_->impact(i, j, CrashInto::Car);
                    if (can_crash(k)) drag_->impact(k, j, CrashInto::Car);
                }
                if (i == 0 && racers_[k].remote) racers_[k].remote->bumped(j);
                if (human(i)) racers_[k].mover.full_for_a_while();
                for (const size_t p : {i, k}) {
                    if (!human(p)) continue;
                    player_impact_[p] = (std::max)(player_impact_[p], j);
                    if (p == 0) step_car_hit_ = (std::max)(step_car_hit_, j);
                    if (j > step_impact_[p]) step_impact_[p] = j, step_wall_[p] = false;
                }
            }
    if (traffic_) step_traffic(running);
    if (train_) step_train(*train_, running);
    if (plane_) step_plane(*plane_);
    step_props();
    collect_body_contacts();
    for (SimRacer& r : racers_) {
        const EndTouches touched = r.vehicle->take_end_touches();
        r.front_touch.update(touched.front, step_);
        r.rear_touch.update(touched.rear, step_);
    }
    clock_ += step;
    for (size_t p = 0; p < humans_; ++p)
        if (drift_[p]) update_drift(p);
    update_style();
    step_impact_ = {};
}

void RaceSimulation::collect_body_contacts() {
    auto keep = [this](const BodyContacts& c) {
        for (int i = 0; i < c.count && body_contacts_.size() < kKeptContacts; ++i)
            body_contacts_.push_back(c.list[static_cast<size_t>(i)]);
    };
    auto take = [&keep](Vehicle& v) {
        keep(v.take_contacts());
        keep(v.take_road_contacts());
    };
    for (const SimRacer& r : racers_) take(*r.vehicle);
    if (drag_) collect_hits();
    for (size_t k = 0; traffic_ && k < traffic_->size(); ++k) take(*traffic_->car(k).vehicle);
}

void RaceSimulation::collect_hits() {
    hits_.resize(racers_.size());
    for (size_t i = 0; i < racers_.size(); ++i) {
        const BodyHits h = racers_[i].vehicle->take_hits();
        for (int k = 0; k < h.count && hits_[i].size() < kKeptContacts; ++k)
            hits_[i].push_back(h.list[static_cast<size_t>(k)]);
    }
}

// Ein Bild der Drift-Wertung mit dem Stand des Spielers (game/drift_scoring.h).
void RaceSimulation::update_drift(size_t player) {
    const Vehicle& v = *racers_[player].vehicle;
    const RacerStatus& me = race_->racer(player);
    DriftFrame f;
    f.dt = static_cast<float>(step_);
    f.now = clock_;
    f.speed = v.speed();
    f.forward_speed = v.forward_speed();
    f.slip = f.forward_speed < 1.0f ? 0.0f : v.slip_angle();  // 0x464ea0
    f.yaw_rate = v.yaw_rate();
    f.progress = me.progress;
    f.lap = (std::max)(me.max_lap, 0);
    f.wrong_way = me.wrong_way;
    f.impact = step_impact_[player];
    f.wall = step_wall_[player];
    f.x = v.position().x;
    f.y = v.position().y;
    f.finished = me.finished;
    // Bonusbelag: Räder auf Belag 3 (CarState+0x314, 0x43e6e0).
    for (int k = 0; k < 4; ++k) f.bonus_wheels += v.wheel(k).grounded && v.wheel(k).surface == 3;
    f.top_speed = v.theoretical_top_speed();
    drift_[player]->update(f);
    if (drift_[player]->take_reset_request()) request_player_reset(player);
}

void RaceSimulation::handle_events() {
    for (RaceEvent e : race_->take_events()) {
        if (e.type == RaceEventType::Reset && e.racer >= 0 && size_t(e.racer) < racers_.size()) {
            SimRacer& r = racers_[size_t(e.racer)];
            if (drag_) {  // im Drag zurück auf die eigene Spur (0x4264d0)
                const float lane = drag_->reset_lane(size_t(e.racer));
                const RouteSample s = race_->route().at(race_->route().project(e.pose.position).distance, lane);
                e.pose.position.x = s.point.x;
                e.pose.position.y = s.point.y;
                collision_->ground_height_at(s.point.x, s.point.y, e.pose.position.z);
            } else if (e.value == ZoneReset && r.ai && r.ai->has_line()) {
                // Rücksetzzone Typ 2 (0x427f53 setzt nur car+0x87c, 0x4314a0 setzt um): wie reset_racer auf die Linie.
                r.ai->line_pose(race_->racer(size_t(e.racer)).sample.distance, e.pose.position, e.pose.heading);
            }
            // A zone of type 3 always gives the full speed (0x427f24).
            const float speed =
                e.value == ZoneResetToTarget
                    ? kMostResetSpeed
                    : reset_speed(state_of(size_t(e.racer)), race_->racer(size_t(e.racer)).sample.tangent);
            r.vehicle->reset(e.pose.position, e.pose.heading, speed);
            if (e.racer == 0) style_->car_reset();
            // Eigene Regeln mit Verkehr: kein Verkehrsauto an der Stelle, auf die zurückgesetzt wird, und mitzählen,
            // wie oft es hintereinander dieselbe Stelle ist.
            if (traffic_) {
                traffic_->clear_around(e.pose.position, 12.0f);
                const Vec3 d = e.pose.position - r.last_reset;
                r.same_reset = dot(d, d) < 100.0f ? r.same_reset + 1 : 0;
                r.last_reset = e.pose.position;
            }
            if (r.ai) r.ai->notify_reset();
            r.front_touch = r.rear_touch = {};
            r.stuck_for = 0;
            r.anchor = e.pose.position;
        }
        events_.push_back(e);
    }
}

void RaceSimulation::update(float dt, double time_scale) {
    step_ = kStep * time_scale;
    const bool running = race_->state() == RaceState::Running;
    // Höchstens ein Bild Rückstand, mindestens 0,25 s: bei Zeitraffer (-speed) geht keine Zeit verloren.
    accumulator_ = (std::min)(accumulator_ + dt, (std::max)(0.25f, dt));
    while (accumulator_ >= step_) {
        physics_step(running);
        accumulator_ -= static_cast<float>(step_);
    }

    std::vector<VehicleState> states;
    states.reserve(racers_.size());
    for (size_t i = 0; i < racers_.size(); ++i) states.push_back(state_of(i));
    race_->update(dt, states);
    // Motorschaden und Totalschaden (nach der Zielwertung: wer im Ziel ist, bleibt gewertet).
    if (drag_)
        for (size_t i = 0; i < racers_.size(); ++i)
            if (drag_->car(i).status) race_->retire(int(i), drag_->car(i).status);
    handle_events();

    for (size_t i = 0; i < racers_.size(); ++i) {
        SimRacer& r = racers_[i];
        if (r.remote) continue;  // its own game puts it back
        // Own rule: a car (the player's too) that fell out of the world comes back to the route. One that lies on the
        // road does not fall, its body rests there (Vehicle::meet_road).
        if (running && !race_->racer(i).finished && fell_out(*r.vehicle) &&
            (r.same_reset > 0 ? reset_ahead(i, states[i], 30.0f) : reset_racer(i, states[i], 0.0f)))
            continue;
        const bool computer = r.ai || (drag_ && drag_->car(i).ai);
        if (!computer || !running || race_->racer(i).finished) {  // der Spieler darf stehen bleiben
            r.stuck_for = 0;
            r.anchor = states[i].position;
            r.best_progress = race_->racer(i).progress;
            r.no_progress_for = 0;
            continue;
        }
        // Own rule: a computer's car that gains less than kNoProgressDistance on the route in kNoProgressTime (for
        // example back and forth in a corner) is put back ahead, like one that stands.
        const float progress_m = race_->racer(i).progress * race_->route().length();
        if (progress_m > r.best_progress * race_->route().length() + kNoProgressDistance) {
            r.best_progress = race_->racer(i).progress;
            r.no_progress_for = 0;
        } else {
            r.no_progress_for += dt;
        }
        if (r.no_progress_for > kNoProgressTime) {
            r.stuck_for = kStuckReset + 1;
            r.no_progress_for = 0;
            r.best_progress = race_->racer(i).progress;
        }
        // Own rule: a computer's car that does not get kStuckDistance away in kStuckReset is put on the node of the
        // route a little ahead. The closest node (0x4314a0) is often just where it hangs (median, corner of a house).
        // An opponent on the road network gets itself free (GetUnstuck), for it only kNoProgressTime counts.
        const Vec3 moved = states[i].position - r.anchor;
        if (dot(moved, moved) > kStuckDistance * kStuckDistance) {
            r.anchor = states[i].position;
            r.stuck_for = 0;
        } else if (!r.ai || !r.ai->acts()) {
            r.stuck_for += dt;
        }
        if (r.ai && r.ai->wants_reset() && reset_racer(i, states[i], 0.0f)) continue;
        if (r.stuck_for > kStuckReset && reset_ahead(i, states[i], 30.0f)) r.stuck_for = 0;
    }
    handle_events();
}

bool RaceSimulation::reset_ahead(size_t i, VehicleState state, float ahead) {
    // Eigene Regel mit Verkehr: Landet das Auto immer wieder auf demselben Knoten (die Route läuft auf manchen
    // Sprintstrecken neben der Straße, dort bleibt es unten liegen), geht es je Wiederholung weiter voraus und sucht
    // den Boden von weiter oben.
    const int repeat = racers_[i].same_reset;
    state.position.z += repeat > 0 ? 15.0f : 0.0f;
    return reset_racer(i, state, ahead + 120.0f * float(repeat));
}

std::vector<RaceEvent> RaceSimulation::take_events() {
    std::vector<RaceEvent> out;
    out.swap(events_);
    return out;
}

}  // namespace nfsu
