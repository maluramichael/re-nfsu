#include "game/race_simulation.h"

#include <algorithm>
#include <stdexcept>

#include "assets/chunk.h"
#include "core/file.h"

namespace nfsu {
namespace {

constexpr float kMaxLane = 8.0f;  // m, größte Spur der KI quer zur Route (eigener Wert)

// KI-Befehle auf die Fahrphysik: gleiche Lenkrichtung (beide positiv = Kurswinkel wächst = links, y links).
// Rückwärts: Mit Automatik legt Vehicle bei Stillstand und Bremse den Rückwärtsgang ein und tauscht dann
// Gas und Bremse (vehicle.cpp update_gearbox), also kommt der Gaswunsch auf die Bremse.
VehicleControls to_vehicle(const DriveControls& d) {
    VehicleControls v;
    v.steer = std::clamp(d.steer, -1.0f, 1.0f);
    if (d.reverse) {
        v.brake = d.throttle;
    } else {
        v.throttle = d.throttle;
        v.brake = d.brake;
    }
    v.automatic = true;
    return v;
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
    ai_tuning_ = load_racer_ai_tuning(globalb);
    rubber_strength_ = setup.rubber_strength;
    catch_up_ = setup.catch_up;
    traffic_level_ = setup.mode == DriveMode::Drift ? 0 : setup.traffic_level;
    test_pilot_ = setup.test_pilot;
    pilot_speed_ = setup.mode == DriveMode::Drift ? (std::min)(setup.pilot_speed, kDriftPilotSpeed) : setup.pilot_speed;

    const ChunkFile trackb = ChunkFile::load(path_join(data_dir, info_.trackb_path()));
    track_ = load_track_data(trackb);
    collision_ = std::make_unique<TrackCollision>(TrackCollision::load(trackb));
    RaceConfig config = RaceConfig::for_track(info_, setup.laps, setup.reverse);
    config.knockout = setup.knockout;
    race_ = std::make_unique<Race>(track_, config, collision_.get());

    std::vector<std::string> cars = {setup.player_car};
    // Im Drift keine Gegner auf der Strecke (EventDesc +0x128 im Drift 0, rivals.md); sie punkten nur in der Wertung.
    if (setup.mode != DriveMode::Drift) cars.insert(cars.end(), setup.opponent_cars.begin(), setup.opponent_cars.end());
    // Drag: vier Startplätze, Spieler und Gegner werden darauf verteilt (game/drag_race).
    const bool dragging = setup.mode == DriveMode::Drag;
    if (dragging) {
        DragSettings d;
        d.difficulty = setup.difficulty;
        d.career = setup.career;
        d.seed = setup.seed;
        if (cars.size() > 4) cars.resize(4);
        drag_ = std::make_unique<DragRace>(trackb, race_->route(), *collision_, ai_tuning_, d);
    }
    std::vector<StartPose> grid = race_->grid(dragging ? 4 : int(cars.size()));
    if (dragging) {
        const std::vector<StartPose> marks = grid;
        const std::vector<int> slots = DragRace::grid_slots(int(cars.size()), setup.career, setup.seed);
        for (size_t k = 0; k < cars.size(); ++k) grid[k] = marks[size_t(slots[k])];
    }
    for (size_t k = 0; k < cars.size(); ++k) {
        const bool human = k == 0;
        race_->add_racer(human ? "Spieler" : cars[k], human);
        SimRacer r;
        r.car = cars[k];
        r.skill = !human && k - 1 < setup.opponent_skills.size() ? setup.opponent_skills[k - 1] : setup.ai_skill;
        const CarInfo& stock = find_car_info(car_infos_, cars[k]);
        const UpgradeSpec spec = setup.upgrades ? *setup.upgrades : UpgradeSpec::all(setup.tune);
        bool tuned = false;
        for (int l : spec.level) tuned = tuned || l > 0;
        const bool rebuild = tuned || setup.mode == DriveMode::Drift;
        r.vehicle = std::make_unique<Vehicle>(rebuild ? upgraded(stock, spec, setup.mode) : stock, *collision_);
        r.vehicle->set_mode(setup.mode, setup.difficulty);
        r.vehicle->reset(grid[k].position, grid[k].heading);
        const bool computer_drives = !human || (setup.autodrive && !setup.test_pilot);
        if (drag_) drag_->add(*r.vehicle, computer_drives, r.skill);  // statt AiDriver
        const bool line_pilot = human && setup.autodrive && !setup.test_pilot && setup.time_trial && info_.open;
        if (line_pilot) {
            const Route& route = race_->route();
            const float to = race_->boundaries()[size_t(race_->finish_index())] * 0.01f * route.length();
            r.pilot =
                std::make_unique<LineDriver>(build_racing_line(route, *collision_, track_.zones, grid[k].position,
                                                               route.project(grid[k].position).distance, to + 100.0f,
                                                               measure_line_settings(r.vehicle->info())),
                                             *collision_, track_.zones, setup.reverse, to);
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
            r.ai = std::make_unique<AiDriver>(race_->route(), s, &track_);
            const TrackCollision* walls = collision_.get();
            r.ai->set_visibility([walls](Vec3 from, Vec3 to) {
                // Zwei Linien im Abstand der Autobreite, 0,7 m über dem Bezugspunkt; nur Flag-2-Wände.
                const Vec3 d = normalize(Vec3{to.x - from.x, to.y - from.y, 0});
                const Vec3 side = Vec3{-d.y, d.x, 0} * 0.9f;
                const Vec3 up{0, 0, 0.7f};
                SegmentHit hit;
                return !walls->sweep(from + side + up, to + side + up, polygon_kind::Wall, hit) &&
                       !walls->sweep(from - side + up, to - side + up, polygon_kind::Wall, hit);
            });
        }
        racers_.push_back(std::move(r));
    }
    build_ai_line(grid);
    if (setup.mode == DriveMode::Drift) {
        const Vehicle& me = *racers_[0].vehicle;
        drift_ = std::make_unique<DriftScoring>(load_style_item(globalb, 0), ai_tuning_, me.performance_class(),
                                                me.performance_measure(), setup.difficulty, track_.zones,
                                                setup.reverse ? 1 : 0, setup.opponent_cars, uint32_t(setup.track_id),
                                                setup.opponent_skills, setup.drift_factor);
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
        t.start_distance = race_->route().project(grid[0].position).distance;
        std::vector<TrafficRacer> start = racer_view();
        for (TrafficRacer& r : start) r.route_distance = race_->route().project(r.position).distance;
        traffic_ =
            std::make_unique<Traffic>(load_road_network(trackb), track_.zones, info_, race_->route(), *collision_,
                                      traffic_kinds(load_car_types(globalb), setup.track_id), car_infos_, t, start);
        // Die eigenen Gegner weichen ihm aus (Straße: Boden nahe der Autohöhe, keine Wand).
        if (drag_) drag_->set_obstacles(&obstacles_);
        const TrackCollision* walls = collision_.get();
        for (SimRacer& r : racers_)
            if (r.ai)
                r.ai->set_obstacles(&obstacles_, [walls](Vec3 p) {
                    SurfaceHit hit;
                    std::vector<SphereContact> probe;
                    return walls->surface_at(p.x, p.y, p.z + 3.0f, hit) && hit.height > p.z - 3.0f &&
                           walls->sphere_contacts({p.x, p.y, hit.height + 0.8f}, 1.2f, polygon_kind::Wall, probe) == 0;
                });
    }
    setup_style(globalb, setup);
    race_->start();
}

// Eigene Regel (Karten 3514, 3522): eine fahrbare Linie für alle KI-Autos des Rennens, ab dem hintersten Startplatz
// einmal ganz herum (Rundkurs, Ende quer am Start) bzw. bis zum Ende der Route. Suchbreite 100 m: Auf TRACKB1008
// liegen beide Fahrbahnen bis 80 m neben der Route. 2,5 m Abstand zu Rücksetzzonen, damit ein Auto neben der Linie
// nicht hineingerät (1006 bei 275 m). 2,4 m Abstand zu Wänden statt 1,6 m wie beim Prüffahrer: Die KI pendelt um ihre
// Linie, mit 1,6 m streifte sie an Engstellen die Wand (alle 32 Rennen zusammen 123 statt 74 Rücksetzungen).
// Der Start ist frei wählbar, weil der hinterste Startplatz dicht an einer Wand stehen kann (1008 rückwärts).
// Kostet je nach Länge 0,4 bis 3 s beim Laden.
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
    LineSettings settings;
    settings.half_width = 100.0f;
    settings.zone_margin = 2.5f;
    settings.clearance = 2.4f;
    settings.end_at_start = route.closed();
    settings.free_start = true;
    const float to = route.closed() ? rear_d + route.length() : route.length();
    const RacingLine corridor =
        build_racing_line(route, *collision_, track_.zones, grid[rear].position, rear_d, to, settings);
    const TrackCollision* walls = collision_.get();
    std::vector<SphereContact> probe;
    // Boden nahe der Höhe der gemeinsamen Linie (2 m darüber bis 3,5 m darunter wie build_racing_line) und 1,6 m
    // Abstand zu Wänden.
    const AiDriver::GroundAt free_at = [&](Vec3 p, float near_z, float& z) {
        SurfaceHit hit;
        if (!walls->surface_at(p.x, p.y, near_z + 2.0f, hit) || hit.height < near_z - 3.5f) return false;
        z = hit.height;
        return walls->sphere_contacts({p.x, p.y, z + 0.8f}, 1.6f, polygon_kind::Wall, probe) == 0;
    };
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
        VehicleState s = state;
        if (ahead != 0) {
            const Vec3 p = race_->route().smooth_at(race_->racer(i).sample.distance + ahead).point;
            s.position = {p.x, p.y, state.position.z};
        }
        return race_->request_reset(int(i), s);
    }
    StartPose pose;
    ai->line_pose(race_->racer(i).sample.distance + ahead, pose.position, pose.heading);
    return race_->request_reset_to(int(i), pose);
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
        out.push_back(r);
    }
    return out;
}

// Verkehr bewegen, dann Stöße Rennauto gegen Verkehr.
void RaceSimulation::step_traffic(bool running) {
    traffic_->step(kStep, racer_view(), running);
    for (size_t i = 0; i < racers_.size(); ++i) {
        if (out_of_race(i) || (i == 0 && test_pilot_)) continue;  // der Test-Pilot gleitet durch Autos
        float j = 0;
        if (!traffic_->collide(*racers_[i].vehicle, &j)) continue;
        ++traffic_contacts_;
        if (drag_ && running && !race_->racer(i).finished) drag_->impact(i, j);
        if (i == 0) {
            player_impact_ = (std::max)(player_impact_, j);
            step_traffic_hit_ = (std::max)(step_traffic_hit_, j);
            if (j > step_impact_) step_impact_ = j, step_wall_ = false;
        }
    }
}

VehicleState RaceSimulation::state_of(size_t i) const {
    const Vehicle& v = *racers_.at(i).vehicle;
    VehicleState s;
    s.position = v.position();
    s.forward = v.forward();
    s.velocity = v.velocity();
    return s;
}

void RaceSimulation::set_player_controls(const VehicleControls& c) {
    const int shift = player_controls_.shift != 0 ? player_controls_.shift : c.shift;
    const bool nitrous = player_controls_.nitrous || c.nitrous;  // bis zum nächsten Physikschritt halten
    player_controls_ = c;
    player_controls_.shift = shift;
    player_controls_.nitrous = nitrous;
}

void RaceSimulation::request_player_reset() {
    race_->request_reset(0, state_of(0));
}

bool RaceSimulation::car_visible(size_t i) const {
    if (!out_of_race(i)) return true;
    const float t = racers_.at(i).knocked_for;
    return t < kKnockoutFade && (int(t * 60.0f) & 1) == 0;  // 0x570b90: je Bild im Wechsel
}

float RaceSimulation::resolve_walls(Vehicle& v) {
    return resolve_wall_contacts(*collision_, v, contacts_, wall_contacts_);
}

// RacerAI::UpdateRubberBand 0x44bd10 je KI-Auto alle 0.3 s (Tabelle [521]), Ziel ist der Spieler (Teilnehmer 0).
// car+0x404 = max(Skala, 1) (0x44bff5); der Rohwert (ctx+0x4b8, Wunschtempo der Original-KI) hat bei der eigenen
// Routen-KI keinen Empfänger.
void RaceSimulation::update_rubber_band(size_t i) {
    SimRacer& r = racers_[i];
    r.rubber_timer += kStep;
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
    r.vehicle->set_power_scale((std::max)(rubber_band_scale(ai_tuning_, in), 1.0f));
}

void RaceSimulation::physics_step(bool running) {
    if (traffic_) traffic_->obstacles(obstacles_);
    for (size_t i = 0; i < racers_.size(); ++i) {
        SimRacer& r = racers_[i];
        if (out_of_race(i)) {
            r.knocked_for += kStep;
            if (r.knocked_for >= kKnockoutFade) continue;  // verschwunden: keine Fahrphysik mehr
        }
        // Vor dem Start hält PhysicsMover 0x477e09 jedes Auto über den Impuls fest (Vehicle::set_pre_race); der Spieler
        // kann dabei Gas geben, der Antrieb läuft frei. Vor den Fahrern setzen: der Prüffahrer plant mit einer Kopie.
        r.vehicle->set_pre_race(!running);
        if (i == 0 && test_pilot_ && running) {
            // Test-Pilot: auf der geglätteten Linie weiter, Blickrichtung entlang der Route.
            const Route& route = race_->route();
            if (pilot_distance_ < 0) pilot_distance_ = route.project(r.vehicle->position()).distance;
            pilot_distance_ += pilot_speed_ * kStep;
            const RouteSample s = route.smooth_at(pilot_distance_);
            // Die Route trägt keine Höhe: Boden unter dem Punkt, gesucht bis 3 m über dem Auto (Brücken bleiben
            // unten), sonst der höchste Boden.
            Vec3 p = s.point;
            SurfaceHit hit;
            if (collision_->surface_at(p.x, p.y, r.vehicle->position().z + 3.0f, hit))
                p.z = hit.height;
            else
                collision_->ground_height_at(p.x, p.y, p.z);
            r.vehicle->glide(p, std::atan2(s.tangent.y, s.tangent.x), pilot_speed_, true);
            r.last_controls = VehicleControls{};
            r.last_controls.throttle = 1;
            continue;
        }
        VehicleControls c;
        if (drag_) {
            r.vehicle->set_start_line(!running);
            c = drag_->controls(i, player_controls_, running, race_->racer(i).finished, kStep);
            if (i == 0) player_controls_.shift = 0, player_controls_.nitrous = false;
        } else if (r.ai) {
            c = to_vehicle(r.ai->update(state_of(i), kStep, running));
        } else if (r.pilot) {
            if (running) c = r.pilot->drive(*r.vehicle);
        } else {
            c = player_controls_;
            player_controls_.shift = 0;
            player_controls_.nitrous = false;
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
        if (running && r.ai && i != 0) update_rubber_band(i);
        // Nitro der KI (0x44cac0 mit Wartezeit 0x462b30): alle vier Räder am Boden (+0x3cc == 4), mindestens Gang 2
        // ([0x700784] im Straßenrennen), Wartezeit des Könnens abgelaufen. Nicht nachgebaut: die Wandprüfung je
        // Kontakt (0x466500), 0x44cb90 und 0x44cca0 (Inhalt offen) und die Freigabe auf der letzten Geraden.
        if (running && r.ai) {
            r.nitro_wait += kStep;
            const Vehicle& v = *r.vehicle;
            if (v.nitrous_left() > 0 && !v.nitrous_on() && v.wheels_on_ground() == 4 && v.gear() >= 2 &&
                r.nitro_wait >= ai_tuning_.nitro_wait(r.skill)) {
                c.nitrous = true;
                r.nitro_wait = 0;
            }
        }
        r.vehicle->step(c, kStep);
        const int walls_before = wall_contacts_;
        const float wall = resolve_walls(*r.vehicle);
        if (i == 0 && wall > step_impact_) step_impact_ = wall, step_wall_ = true;
        if (i == 0 && wall_contacts_ > walls_before) {
            player_wall_.touched = true;
            player_wall_.impact = (std::max)(player_wall_.impact, wall);
        }
        if (drag_) {
            const bool racing = running && !race_->racer(i).finished;
            if (racing) drag_->impact(i, wall);
            drag_->after_step(i, racing);
        }
    }
    // Auto gegen Auto nach allen Schritten (Vehicle::collide), jedes Paar einmal.
    for (size_t i = 0; i < racers_.size(); ++i)
        for (size_t k = i + 1; k < racers_.size(); ++k)
            // Ausgeschiedene Gegner stoßen nicht mehr an (vermutet, sie sind nur noch ein blinkendes Bild).
            if (float j = 0;
                !out_of_race(i) && !out_of_race(k) && Vehicle::collide(*racers_[i].vehicle, *racers_[k].vehicle, &j)) {
                ++car_contacts_;
                if (drag_ && running && !test_pilot_) {  // der Test-Pilot gleitet auch durch Autos
                    if (!race_->racer(i).finished) drag_->impact(i, j);
                    if (!race_->racer(k).finished) drag_->impact(k, j);
                }
                if (i == 0) {
                    player_impact_ = (std::max)(player_impact_, j);
                    step_car_hit_ = (std::max)(step_car_hit_, j);
                    if (j > step_impact_) step_impact_ = j, step_wall_ = false;
                }
            }
    if (traffic_) step_traffic(running);
    clock_ += kStep;
    if (drift_) update_drift();
    update_style();
    step_impact_ = 0;
}

// Ein Bild der Drift-Wertung mit dem Stand des Spielers (game/drift_scoring.h).
void RaceSimulation::update_drift() {
    const Vehicle& v = *racers_[0].vehicle;
    const RacerStatus& me = race_->racer(0);
    DriftFrame f;
    f.dt = kStep;
    f.now = clock_;
    f.speed = v.speed();
    f.forward_speed = v.forward_speed();
    f.slip = f.forward_speed < 1.0f ? 0.0f : v.slip_angle();  // 0x464ea0
    f.yaw_rate = v.yaw_rate();
    f.progress = me.progress;
    f.lap = (std::max)(me.max_lap, 0);
    f.wrong_way = me.wrong_way;
    f.impact = step_impact_;
    f.wall = step_wall_;
    f.x = v.position().x;
    f.y = v.position().y;
    f.finished = me.finished;
    // Bonusbelag: Räder auf Belag 3 (CarState+0x314, 0x43e6e0).
    for (int k = 0; k < 4; ++k) f.bonus_wheels += v.wheel(k).grounded && v.wheel(k).surface == 3;
    f.top_speed = v.theoretical_top_speed();
    drift_->update(f);
    if (drift_->take_reset_request()) request_player_reset();
}

void RaceSimulation::handle_events() {
    for (RaceEvent e : race_->take_events()) {
        if (e.type == RaceEventType::Reset && e.racer >= 0 && size_t(e.racer) < racers_.size()) {
            SimRacer& r = racers_[size_t(e.racer)];
            if (drag_) {  // im Drag zurück auf die eigene Spur (0x4264d0)
                const float lane = drag_->car(size_t(e.racer)).lane;
                const RouteSample s = race_->route().at(race_->route().project(e.pose.position).distance, lane);
                e.pose.position.x = s.point.x;
                e.pose.position.y = s.point.y;
                collision_->ground_height_at(s.point.x, s.point.y, e.pose.position.z);
            } else if (e.value == ZoneReset && r.ai && r.ai->has_line()) {
                // Rücksetzzone Typ 2 (0x427f53 setzt nur car+0x87c, 0x4314a0 setzt um): wie reset_racer auf die Linie.
                r.ai->line_pose(race_->racer(size_t(e.racer)).sample.distance, e.pose.position, e.pose.heading);
            }
            r.vehicle->reset(e.pose.position, e.pose.heading);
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
            r.stuck_for = 0;
            r.anchor = e.pose.position;
        }
        events_.push_back(e);
    }
}

void RaceSimulation::update(float dt) {
    const bool running = race_->state() == RaceState::Running;
    // Höchstens ein Bild Rückstand, mindestens 0,25 s: bei Zeitraffer (-speed) geht keine Zeit verloren.
    accumulator_ = (std::min)(accumulator_ + dt, (std::max)(0.25f, dt));
    while (accumulator_ >= kStep) {
        physics_step(running);
        accumulator_ -= kStep;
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
        // Eigene Regel: Fällt ein Auto (auch der Spieler) senkrecht schneller als kFallSpeed, ist es durch die
        // Welt gefallen (die eigene Kontaktsuche ist nur waagrecht): zurück auf die Route.
        if (running && !race_->racer(i).finished && r.vehicle->velocity().z < -kFallSpeed &&
            r.vehicle->wheels_on_ground() == 0 &&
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
        // Eigene Regel: kommt ein KI-Auto kNoProgressTime Sekunden lang auf der Route nicht kNoProgressDistance
        // weiter (zum Beispiel hin und her in einer Ecke), wird es wie beim Stillstand voraus zurückgesetzt.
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
        // Eigene Regel: kommt ein KI-Auto kStuckReset Sekunden lang nicht kStuckDistance weit, wird es zurückgesetzt,
        // und zwar auf den Routenknoten kurz voraus. Der nächste Knoten (0x4314a0) läge oft genau an der Stelle,
        // an der es hängt (Mittelstreifen, Hausecke).
        const Vec3 moved = states[i].position - r.anchor;
        if (dot(moved, moved) > kStuckDistance * kStuckDistance) {
            r.anchor = states[i].position;
            r.stuck_for = 0;
        } else {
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
