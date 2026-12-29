#include "game/race.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/hash.h"
#include "core/sim_math.h"

namespace nfsu {
namespace {

constexpr float kPi = 3.14159265358979f;

// Konstanten aus Speed.exe 1.4 (Abbild gelesen, Adressen wie bei Caliko06).
constexpr float kStartDefault = 5.0f;         // 0x434810: push 0x40a00000 als Rückfall der Startlinie
constexpr float kSplit1Offset = 33.0f;        // 0x6ccd84
constexpr float kSplit2Offset = 66.0f;        // 0x6ccd80
constexpr float kOpenFinishOffset = 95.0f;    // 0x6ccd7c
constexpr float kPercentWrap = 50.0f;         // 0x6ccabc = -50, 0x6cc93c = 50
constexpr float kCrossingWindow = 25.0f;      // 0x6ccb18: größerer Sprung zählt nicht als Überfahrt
constexpr int kCheckpointsPerLap = 5;         // 0x4338c0: Grenze + Runde * 5
constexpr float kGridFirst = 100.0f;          // 0x6b7c34: erste Reihe 100 m nach Routenanfang
constexpr float kGridRowGap = 17.0f;          // 0x6b7c2c
constexpr float kGridLateral = 3.0f;          // 0x6b7c30
constexpr float kWrongWayAngle = 110.0f;      // 0x6b7b08 / 0x6b7b0c, Grad
constexpr float kWrongWayHysteresis = 10.0f;  // 0x6b7b10, Grad, solange schon falsch
constexpr float kMphPerMs = 2.237f;           // 0x6cc9f0
constexpr float kWrongWayMinMph = 10.0f;      // 0x6b7b14
constexpr float kResetProbeZ = 99999.1f;      // 0x4314a0: Bodenabfrage ab 0x47c34f8d
constexpr float kNodeAboveRoad = 1.0f;        // m, own value: nodes lie on the road within 1 cm, else over a gap
constexpr float kNoRoad = -99999.0f;          // m, height where no road is
constexpr double kResetHold = 2.0;            // 0x6b7b5c: nach einem Reset (car+0x888), I: Sperrzeit

float deg(float d) {
    return d * (kPi / 180.0f);
}

// |a - b| als Winkel in [0, pi].
float angle_between(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 2.0f * kPi);
    return d > kPi ? 2.0f * kPi - d : d;
}

}  // namespace

RaceConfig RaceConfig::for_track(const TrackInfo& info, int laps, bool reverse) {
    RaceConfig c;
    c.laps = laps;
    c.reverse = reverse;
    c.open = info.open;
    return c;
}

int RacerStatus::display_lap(int target) const {
    const int shown = lap + 1;
    return shown < 1 ? 1 : (target > 0 && shown > target ? target : shown);
}

Race::Race(const TrackData& track, const RaceConfig& config, const GroundSource* ground)
    : track_(track), config_(config), ground_(ground), route_(track_, config.reverse) {
    // 0x434270: Rundenziel; offene Strecke (0x78a318) oder Drag erzwingen 1.
    lap_target_ = config_.laps < 1 ? 1 : config_.laps;
    if (config_.open) lap_target_ = 1;
    if (config_.free_run) lap_target_ = 0;
    setup_boundaries();
}

// 0x434640: Grenze aus einem Marker (auf die Route projiziert, Prozent) oder aus dem Rückfallwert.
// ordinal != 0 wählt unter gleichnamigen Markern den mit dieser Ordnungszahl. Rückgabe -1: weggelassen.
int Race::add_boundary(const char* marker, float default_percent, int ordinal) {
    if (default_percent > 100.0f) default_percent -= 100.0f;
    const TrackMarker* m = ordinal != 0 ? track_.marker_with_ordinal(marker, ordinal) : track_.marker(marker);
    if (m) {
        boundaries_.push_back(route_.project(m->position).fraction * 100.0f);
        return int(boundaries_.size()) - 1;
    }
    if (default_percent >= 0.0f) {
        boundaries_.push_back(default_percent);
        return int(boundaries_.size()) - 1;
    }
    return -1;
}

// 0x434810: Reihenfolge der Grenzen je Richtung (Zeichenketten bei 0x434837..0x4349aa).
void Race::setup_boundaries() {
    using namespace marker_name;
    boundaries_.clear();
    if (!config_.reverse) {
        start_index_ = add_boundary(ForwardStartLine, kStartDefault, 0);
        const float s = boundaries_[start_index_];
        add_boundary(SplitTimeBoundary1, s + kSplit1Offset, 0);
        add_boundary(SplitTimeBoundary2, s + kSplit2Offset, 0);
        add_boundary(SplitTimeBoundary3, -1.0f, 0);
        finish_index_ = config_.open ? add_boundary(ForwardFinishLine, s + kOpenFinishOffset, config_.finish_ordinal)
                                     : start_index_;
    } else {
        start_index_ = add_boundary(BackwardStartLine, kStartDefault, config_.finish_ordinal);
        const float s = boundaries_[start_index_];
        add_boundary(SplitTimeBoundary3, -1.0f, 0);
        add_boundary(SplitTimeBoundary2, s + kSplit1Offset, 0);
        add_boundary(SplitTimeBoundary1, s + kSplit2Offset, 0);
        finish_index_ = config_.open ? add_boundary(BackwardFinishLine, s + kOpenFinishOffset, 0) : start_index_;
    }
}

float Race::ground_z(float x, float y, float probe_z, float fallback) const {
    GroundHit hit;
    if (!ground_) return fallback;
    // 0x440a40: findet sich nichts unter dem Punkt, sucht ein zweiter Durchgang ohne Höhengrenze. Nötig, weil
    // Startmarker bis 5,5 m unter der Fahrbahn liegen (TRACKB1102 rückwärts, Event 7).
    if (ground_->query({x, y, probe_z}, hit) || ground_->query({x, y, kResetProbeZ}, hit)) return hit.height;
    return fallback;
}

// Grid__GetStartPositions 0x422580.
std::vector<StartPose> Race::grid(int count) const {
    const char* name = config_.reverse ? marker_name::BackwardStartingPosition : marker_name::ForwardStartingPosition;
    std::vector<StartPose> poses;
    if (track_.marker_count(name) >= count) {
        const uint32_t h = string_hash(name);
        for (int k = 0; k < count; ++k) {
            const TrackMarker* found = nullptr;
            for (const TrackMarker& m : track_.markers)
                if (m.name_hash == h && m.ordinal == k) {
                    found = &m;
                    break;
                }
            if (!found) break;  // eine Ordnungszahl fehlt: alles neu erzeugen
            // Die Bodenabfrage ersetzt z immer (0x422823), gefragt wird knapp über dem Marker.
            const Vec3 p = found->position;
            poses.push_back({{p.x, p.y, ground_z(p.x, p.y, p.z + 1.0f, p.z)}, found->heading()});
        }
    }
    if (int(poses.size()) == count) return poses;

    // Rückfall: Reihen ab 100 m im Abstand 17 m, seitlich +3 / -3 (gerade / ungerade), 0x443c90 für jeden Platz.
    // 0x443c90 rechnet auf dem vorwärts laufenden Spline; rückwärts wird hier auf dieselbe Stelle umgerechnet. (I)
    poses.clear();
    for (int k = 0; k < count; ++k) {
        // NOLINTNEXTLINE(bugprone-integer-division): Reihennummer, ganzzahlig gewollt
        const float forward = float(k / 2) * kGridRowGap + kGridFirst;
        const float lateral = (k % 2 == 0) ? kGridLateral : -kGridLateral;
        const RouteSample s =
            config_.reverse ? route_.at(route_.length() - forward, -lateral) : route_.at(forward, lateral);
        poses.push_back({{s.point.x, s.point.y, ground_z(s.point.x, s.point.y, kResetProbeZ, 0.0f)},
                         sim::atan2(s.tangent.y, s.tangent.x)});
    }
    return poses;
}

int Race::add_racer(const std::string& name, bool human) {
    if (state_ != RaceState::Grid) throw std::logic_error("Race: Teilnehmer nur vor dem Start eintragen");
    RacerStatus r;
    r.name = name;
    r.human = human;
    r.position = int(racers_.size()) + 1;
    racers_.push_back(r);
    cursors_.emplace_back();
    last_reset_.push_back(-1e9);
    has_sample_.push_back(false);
    return int(racers_.size()) - 1;
}

std::vector<int> Race::standings() const {
    std::vector<int> order(racers_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::sort(order.begin(), order.end(), [&](int a, int b) { return racers_[a].position < racers_[b].position; });
    return order;
}

void Race::start() {
    if (state_ != RaceState::Grid) throw std::logic_error("Race: start() nur einmal");
    state_ = RaceState::Countdown;
    clock_ = 0;
    last_digit_ = 3;
    emit(RaceEventType::Countdown, -1, 3);
}

// 0x434d10: 3 / 2 / 1 je countdown_step Sekunden, danach GO.
int Race::countdown_digit() const {
    if (state_ != RaceState::Countdown) return 0;
    const double step = config_.countdown_step;
    if (clock_ < step) return 3;
    if (clock_ < 2 * step) return 2;
    if (clock_ < 3 * step) return 1;
    return 0;
}

void Race::update(float dt, const std::vector<VehicleState>& states) {
    if (states.size() != racers_.size())
        throw std::invalid_argument("Race::update: " + std::to_string(states.size()) + " Zustände für " +
                                    std::to_string(racers_.size()) + " Teilnehmer");
    clock_ += dt;
    if (state_ == RaceState::Countdown) {
        const int digit = countdown_digit();
        if (digit != 0 && digit != last_digit_) emit(RaceEventType::Countdown, -1, digit);
        last_digit_ = digit;
        if (digit == 0) {
            state_ = RaceState::Running;
            race_time_ = clock_ - 3.0 * config_.countdown_step;
            // 0x434b50 Zustand 4 (GO): höchster Checkpoint 0, offene Strecken beginnen bei Runde 0.
            for (RacerStatus& r : racers_) {
                r.max_checkpoint = 0;
                if (config_.open) {
                    r.lap = 0;
                    r.checkpoint = 0;
                }
                r.lap_start_time = 0;
            }
            emit(RaceEventType::Go, -1);
        }
    } else if (state_ == RaceState::Running) {
        race_time_ += dt;
    }

    for (size_t i = 0; i < racers_.size(); ++i) update_racer(int(i), states[i]);

    if (state_ == RaceState::Running) {
        // Reihenfolge wie 0x435570: erst die Wertung, dann Ausscheiden, dann Rundenziel.
        rank();
        if (config_.knockout && !config_.between_games) knock_out();
        finish_laps();
        rank();
        if (std::all_of(racers_.begin(), racers_.end(), [](const RacerStatus& r) { return r.finished; }))
            state_ = RaceState::Finished;
    }
}

void Race::update_racer(int i, const VehicleState& s) {
    RacerStatus& r = racers_[i];
    r.sample = cursors_[i].update(route_, s.position);
    r.percent = r.sample.fraction * 100.0f;
    r.lap_done = false;
    if (!has_sample_[i]) {
        r.prev_percent = r.percent;  // 0x4333c0: +0x1c beginnt beim aktuellen Wert, keine Überfahrt
        has_sample_[i] = true;
    }
    if (state_ == RaceState::Running && !r.finished && !elsewhere(i)) {
        count_crossings(i);
        const bool was = r.wrong_way;
        r.wrong_way = test_wrong_way(i, s);
        if (r.wrong_way != was) emit(r.wrong_way ? RaceEventType::WrongWayOn : RaceEventType::WrongWayOff, i);
    }
    r.prev_percent = r.percent;
}

// 0x4338c0 mit 0x433650 je Grenze.
void Race::count_crossings(int i) {
    RacerStatus& r = racers_[i];
    const bool closed = route_.closed();
    auto wrap = [closed](float d) {
        if (closed) {
            if (d < -kPercentWrap)
                d += 100.0f;
            else if (d > kPercentWrap)
                d -= 100.0f;
        }
        return d;
    };
    bool new_lap = false;
    for (int k = 0; k < int(boundaries_.size()); ++k) {
        const float cur = wrap(r.percent - boundaries_[k]);
        const float prev = wrap(r.prev_percent - boundaries_[k]);
        if (std::fabs(cur) > kCrossingWindow) continue;  // Sprung (Zurücksetzen, Abkürzung) zählt nicht
        const bool forward = prev < 0.0f && cur >= 0.0f;
        const bool backward = prev >= 0.0f && cur < 0.0f;
        if (backward) {
            if (k == finish_index_) --r.lap;  // rückwärts über die Ziellinie: Runde zurück, max_lap bleibt
            continue;
        }
        if (!forward) continue;
        if (k == finish_index_) {
            ++r.lap;
            if (r.lap > r.max_lap) {
                r.max_lap = r.lap;
                new_lap = true;
            }
        }
        r.checkpoint = k + r.lap * kCheckpointsPerLap;
        if (r.checkpoint > r.max_checkpoint) {
            r.max_checkpoint = r.checkpoint;
            r.checkpoint_times.push_back(race_time_);
            emit(RaceEventType::Checkpoint, i, r.checkpoint, race_time_);
        }
    }

    // 0x434a10: Anteil seit der Ziellinie in [0, 1).
    float since_finish = wrap(r.percent - boundaries_[finish_index_]);
    if (since_finish < 0.0f) since_finish += 100.0f;
    r.progress = float(r.lap) + since_finish * 0.01f;

    if (new_lap) {
        const double t = race_time_ - r.lap_start_time;
        r.lap_times.push_back(t);
        if (r.best_lap == 0 || t < r.best_lap) r.best_lap = t;
        r.lap_start_time = race_time_;
        r.lap_done = true;
        emit(RaceEventType::LapCompleted, i, r.max_lap, t);
    }
}

// Lap Knock Out (0x435570, Block 0x4356dc..0x435756): Die Teilnehmer werden nach Platz durchgegangen. Hat einer in
// diesem Bild eine Runde abgeschlossen und ist Runde + Platz gleich der Teilnehmerzahl, scheiden alle noch Fahrenden
// hinter ihm aus, jeder mit seinem Platz. Bei vier Autos: nach Runde 1 der Vierte, nach Runde 2 der Dritte, nach
// Runde 3 der Zweite.
void Race::knock_out() {
    const std::vector<int> order = standings();
    const int n = int(order.size());
    for (int p = 1; p <= n; ++p) {
        const RacerStatus& trigger = racers_[order[p - 1]];
        if (!trigger.lap_done || trigger.max_lap + p != n) continue;
        for (int q = p + 1; q <= n; ++q) {
            RacerStatus& out = racers_[order[q - 1]];
            if (out.finished) continue;
            out.knocked_out = true;
            finish(order[q - 1], q, RaceEventType::KnockedOut);
        }
    }
}

// 0x435a17: Wer das Rundenziel erreicht hat, bekommt in Platzreihenfolge den kleinsten freien Platz (0x435bd0).
void Race::finish_laps() {
    if (lap_target_ == 0) return;  // free run
    for (const int i : standings()) {
        if (racers_[i].finished || racers_[i].max_lap < lap_target_ || elsewhere(i)) continue;
        int place = 1;
        while (std::any_of(racers_.begin(), racers_.end(),
                           [place](const RacerStatus& r) { return r.finished && r.finish_place == place; }))
            ++place;
        finish(i, place, RaceEventType::Finished);
    }
}

void Race::finish(int i, int place, RaceEventType type) {
    RacerStatus& r = racers_[i];
    r.finished = true;
    r.finish_place = place;
    r.finish_time = race_time_;
    emit(type, i, place, race_time_);
}

// Zone_Find 0x4436d0 je Typ von first bis last: erste Zone des niedrigsten Typs, die (x, y) enthält.
// Auswahlbyte +0x18: -1 passt immer, sonst muss es [0x78a2ec] entsprechen; hier die Richtung (I, siehe track_data.h).
const TrackZone* Race::find_zone(int first, int last, float x, float y) const {
    const int selector = config_.reverse ? 1 : 0;
    for (int type = first; type <= last; ++type)
        for (const TrackZone& z : track_.zones)
            if (z.type == type && (z.selector == -1 || z.selector == selector) && z.contains(x, y)) return &z;
    return nullptr;
}

// Player__WrongWayAndZoneTest 0x430e00 mit Car__ApplyResetZone 0x427ed0.
bool Race::test_wrong_way(int i, const VehicleState& s) {
    RacerStatus& r = racers_[i];
    float route_heading = sim::atan2(r.sample.tangent.y, r.sample.tangent.x);

    // Zonen der Typen 0, 1, 2, 3 in dieser Reihenfolge (0x430e4b..0x430e91).
    const TrackZone* zone =
        find_zone(ZoneNoWrongWay, config_.zone_resets ? ZoneResetToTarget : ZoneDirection, s.position.x, s.position.y);
    if (zone) {
        if (zone->type == ZoneNoWrongWay) return false;
        if (zone->type == ZoneDirection) {
            route_heading = sim::atan2(zone->dir_y, zone->dir_x);
        } else if (zone->z_limit == 0.0f || s.position.z < zone->z_limit) {
            // Rücksetzzone greift (0x427ed0); keine Falschfahrt in diesem Bild.
            if (reset_hold(static_cast<size_t>(i)) <= 0) {
                StartPose pose;
                if (zone->type == ZoneResetToTarget) {
                    pose.position = {zone->target_x, zone->target_y,
                                     ground_z(zone->target_x, zone->target_y, kResetProbeZ, s.position.z)};
                    pose.heading = sim::atan2(zone->dir_y, zone->dir_x);
                    cursors_[i].reset();
                } else {
                    // Type 2 sets car+0x87c, the reset itself is 0x4314a0 (I).
                    pose = reset_pose({s.position, r.sample.distance});
                }
                last_reset_[i] = clock_;
                emit(RaceEventType::Reset, i, zone->type, race_time_, pose);
            }
            return false;
        }
    }

    const bool was = r.wrong_way;
    const float limit = deg(kWrongWayAngle);
    const float extra = was ? deg(kWrongWayHysteresis) : 0.0f;
    if (angle_between(route_heading, s.heading()) + extra < limit) return false;
    if (std::fabs(s.forward_speed()) * kMphPerMs <= kWrongWayMinMph) return was;  // langsam: Zustand halten
    const float vel_heading = sim::atan2(s.velocity.y, s.velocity.x);
    if (angle_between(route_heading, vel_heading) + extra < limit) return false;
    // U: 0x430f80 prüft zusätzlich car+0x3cc < 4 beim ersten Auslösen; Bedeutung offen, weggelassen.
    return true;
}

// 0x434ed0: Wertung nach Zielplatz, sonst nach Fortschritt. Bei Gleichstand bleibt die Startreihenfolge.
// Ausgeschiedene stehen hinter allen, die noch fahren (ihr Fortschritt bleibt stehen, 0x4338c0 läuft nur
// für Zustand 0).
void Race::rank() {
    std::vector<int> order(racers_.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        const RacerStatus& ra = racers_[a];
        const RacerStatus& rb = racers_[b];
        // Ziel, fährt, raus (Lap Knock Out oder im Drag ausgeschieden)
        auto group = [](const RacerStatus& r) { return r.knocked_out || r.retired ? 2 : r.finished ? 0 : 1; };
        if (group(ra) != group(rb)) return group(ra) < group(rb);
        if (ra.finished) return ra.finish_place < rb.finish_place;
        return ra.progress > rb.progress;
    });
    for (size_t p = 0; p < order.size(); ++p) racers_[order[p]].position = int(p) + 1;
}

void Race::retire(int racer, int reason) {
    RacerStatus& r = racers_.at(size_t(racer));
    if (r.finished || state_ != RaceState::Running) return;
    r.finished = true;
    r.retired = reason;
    r.finish_place = int(racers_.size()) - retired_count_++;
    r.finish_time = race_time_;
    emit(RaceEventType::Retired, racer, reason, race_time_);
}

void Race::set_progress(size_t racer, int lap, int max_lap, float progress) {
    RacerStatus& r = racers_.at(racer);
    if (r.finished) return;
    r.lap = lap;
    r.max_lap = max_lap;
    r.progress = progress;
}

void Race::set_outcome(size_t racer, const RaceOutcome& outcome) {
    RacerStatus& r = racers_.at(racer);
    const bool known = r.finished && r.knocked_out == outcome.knocked_out && r.retired == outcome.retired;
    r.finished = true;
    r.finish_place = outcome.place;
    r.finish_time = outcome.time;
    r.best_lap = outcome.best_lap;
    r.knocked_out = outcome.knocked_out;
    r.retired = outcome.retired;
    rank();  // also when the race is over here and update() leaves the order alone
    if (known) return;
    const int i = static_cast<int>(racer);
    if (outcome.retired) {
        emit(RaceEventType::Retired, i, outcome.retired, outcome.time);
    } else {
        emit(outcome.knocked_out ? RaceEventType::KnockedOut : RaceEventType::Finished, i, outcome.place, outcome.time);
    }
}

// 0x4314a0. With a road network onto the node of the road (road_reset.h), else onto the nearest node of the route with
// ground below it, looked for from z = 99999.
StartPose Race::reset_pose(const RoutePlace& car) const {
    if (roads_) {
        const RoadNode* node = road_reset_node(*roads_, route_, car, [this](const RoadNode& n) {
            return !in_reset_zone(n.position) && std::fabs(road_height(n.position) - n.position.z) <= kNodeAboveRoad;
        });
        if (node) {
            const Vec3 travel = node->travel(route_.reverse() ? 1 : 0);
            const Vec3 p = node->position;
            return {{p.x, p.y, road_height(p)}, sim::atan2(travel.y, travel.x)};
        }
    }
    return reset_pose_on_route(car);
}

StartPose Race::reset_pose_on_route(const RoutePlace& car) const {
    const Vec3 tangent = route_.at(car.distance).tangent;  // car+0x818/0x81c
    StartPose pose;
    pose.position = car.position;  // no node with ground: where it is
    pose.heading = sim::atan2(tangent.y, tangent.x);
    float best = -1;
    for (size_t n = 0; n < route_.node_count(); ++n) {
        const Vec3 p = route_.node_position(n);
        const float dx = p.x - car.position.x, dy = p.y - car.position.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        if ((best >= 0 && d >= best) || in_reset_zone(p)) continue;
        float z = car.position.z;  // ohne Bodenquelle bleibt die Höhe des Autos
        if (ground_) {
            GroundHit hit;
            if (!ground_->query({p.x, p.y, kResetProbeZ}, hit)) continue;
            z = hit.height;
        }
        best = d;
        pose.position = {p.x, p.y, z};
    }
    return pose;
}

// Eigene Ergänzung: keine Knoten in Rücksetzzonen, sonst folgt sofort der nächste Reset (einige Routen
// führen ohne Kollision durch solche Zonen, etwa TRACKB1102 Knoten 12 in Zone 10).
bool Race::in_reset_zone(Vec3 p) const {
    return config_.zone_resets && find_zone(ZoneReset, ZoneResetToTarget, p.x, p.y) != nullptr;
}

// Height of the road at a node of the road network, on the level of the node.
float Race::road_height(Vec3 node) const {
    if (!ground_) return node.z;
    GroundHit hit;
    return ground_->query(node + Vec3{0, 0, kNodeAboveRoad}, hit) ? hit.height : kNoRoad;
}

bool Race::request_reset(int racer, const VehicleState& state) {
    const size_t i = size_t(racer);
    const RouteSample here = has_sample_.at(i) ? racers_[i].sample : route_.project(state.position);
    return request_reset_to(racer, reset_pose({state.position, here.distance}));
}

double Race::reset_hold(size_t racer) const {
    return kResetHold - (clock_ - last_reset_.at(racer));
}

bool Race::request_reset_to(int racer, const StartPose& pose) {
    if (reset_hold(static_cast<size_t>(racer)) > 0) return false;
    last_reset_[size_t(racer)] = clock_;
    emit(RaceEventType::Reset, racer, 0, race_time_, pose);
    return true;
}

std::vector<RaceEvent> Race::take_events() {
    std::vector<RaceEvent> out;
    out.swap(events_);
    return out;
}

void Race::emit(RaceEventType type, int racer, int value, double time, StartPose pose) {
    RaceEvent e;
    e.type = type;
    e.racer = racer;
    e.value = value;
    e.time = time;
    e.pose = pose;
    events_.push_back(e);
}

}  // namespace nfsu
