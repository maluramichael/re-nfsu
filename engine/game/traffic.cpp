#include "game/traffic.h"

#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "game/racing_line.h"  // resolve_wall_contacts

namespace nfsu {
namespace {

// Konstanten aus Speed.exe (Adresse dahinter).
constexpr float kTeleportPeriod = 0.3f;    // 0x6b5a34, drag rules
constexpr float kStreetPeriod = 1.0f;      // 0x6b5a30, street rules
constexpr float kPlayerGap = 250.0f;       // 0x6b5a38: neue Plätze und Verschwinden erst ab hier
constexpr int kMovesPerTick = 22;          // 0x598600, street rules: 1
constexpr float kSameSideShare = 0.5f;     // [0x78a2f4]: Anteil in Rennrichtung
constexpr float kSlowPlayer = 20.0f;       // 0x6b5a50 / 0x6b5a5c, m/s
constexpr float kSlowPlayerRange = 50.0f;  // 0x6b5a54
constexpr float kSlowSpawnShare = 0.35f;   // 0x6b5a64
constexpr float kWindowBeginMin = 20.0f;   // 0x6b5a4c
constexpr float kWindowEndMin = 120.0f;    // 0x6b5a48
constexpr float kWindowSlow = 60.0f;       // 0x6b5a68
constexpr float kPlayerLaneShare = 0.5f;   // 0x6b5a58
constexpr float kStandingCar = 1.0f;       // 0x6b5a6c: so ein Auto sperrt das Nachsetzen
constexpr float kCruise = 24.5865f;        // 0x6cc988: 55 mph
constexpr float kAheadTime = 1.3f;         // 0x6b5b98
constexpr float kAheadMin = 8.0f;          // 0x6b5b9c
constexpr float kBrakeRange = 30.0f;       // 0x6b76e0
constexpr float kStopRange = 15.0f;        // 0x6b76e4
constexpr float kBrakeSpeed = 6.0f;        // 0x6cc7a8
constexpr float kMaxClosing = 40.0f;       // 0x6b76e8: darüber kein Spurwechsel
constexpr float kLaneMargin = 0.5f;        // 0x6b7604
constexpr float kMph = 0.447f;             // 0x6cc7a0
constexpr float kAmbientIgnores = 20.0f;   // 0x6ccb4c: Spawnpunkt-Autos übersehen schnellere Rennautos
constexpr float kJunctionRange = 30.0f;    // 0x6b76ec
// Eigene Werte (kinematisches Fahren, die Fahrphysik des Originals ersetzt).
constexpr float kAccel = 3.0f, kBrake = 6.0f, kHardBrake = 10.0f;  // m/s²
constexpr float kLookRange = 45.0f;                                // m Sicht des Fahrers, mindestens
constexpr float kLookSeconds = 2.5f;
constexpr float kLookStep = 4.0f;
constexpr float kJunctionStop = 12.0f;  // m vor der Kreuzung halten
constexpr float kNoLaneSpeed = 6.0f;    // Spurtempo 0 in den Daten
constexpr float kWheelRadius = 0.32f;   // nur für die Raddrehung
constexpr float kNoSpacing = 99999.0f;  // 0x59b3e0
constexpr float kSettle = 1.0f;         // s Stillstand, dann ruht die Fahrphysik eines getroffenen Autos
constexpr float kFallSpeed = 25.0f;
constexpr int kStartTries = 100;    // 0x5991a0, 0x598c80
constexpr int kEndMargin = 10;      // 0x599c40: Knoten Abstand zum Sektionsende
constexpr int kRouteSections = 99;  // 0x599b20: Sektions-ids darunter, darüber die Seitenstraßen

float flat_distance(Vec3 a, Vec3 b) {
    return sim::hypot(a.x - b.x, a.y - b.y);
}

float lane_speed(float v) {
    return v > 0 ? v : kNoLaneSpeed;
}

}  // namespace

int traffic_district(int track_id) {
    return track_id >= 1000 ? 0 : std::clamp(track_id / 10 - 1, 0, 4);
}

std::vector<TrafficKind> traffic_kinds(const std::vector<CarTypeInfo>& cars, int track_id) {
    std::vector<TrafficKind> out;
    const size_t column = size_t(traffic_district(track_id));
    for (const CarTypeInfo& c : cars)
        if (c.is_traffic() && !c.geometry_path.empty() && !c.traffic_paints.empty() && c.traffic_weight[column] > 0)
            out.push_back({c.name, c.traffic_weight[column], c.traffic_paints});
    return out;
}

int race_traffic_level(int event_level, bool drift, int forced) {
    if (drift) return 0;
    if (forced >= 0) return (std::min)(forced, 3);
    // 0x4b5df0 (Sprungtabelle 0x4b62dc): 1, 2, 3 unverändert, sonst 0.
    return event_level >= 1 && event_level <= 3 ? event_level : 0;
}

Traffic::Traffic(RoadNetwork network, const std::vector<TrackZone>& zones, const TrackInfo& info, const Route& route,
                 const TrackCollision& collision, std::vector<TrafficKind> kinds, const std::vector<CarInfo>& car_infos,
                 const TrafficSetup& setup, const std::vector<TrafficRacer>& grid)
    : network_(std::move(network)),
      info_(info),
      route_(route),
      collision_(collision),
      kinds_(std::move(kinds)),
      level_(std::clamp(setup.level, 0, 3)),
      reverse_(setup.reverse),
      street_rules_(setup.street_rules),
      start_distance_(setup.start_distance),
      random_(setup.seed),
      teleport_timer_(setup.street_rules ? kStreetPeriod : kTeleportPeriod) {
    for (const TrackZone& z : zones)
        if (z.type == ZoneTrafficDensity) zones_.push_back(z);
    junction_holder_.assign(network_.junctions.size(), -1);
    if (level_ == 0 || kinds_.empty() || network_.sections.empty()) return;

    // Plätze der Startaufstellung und des Nachsetzens: erlaubte Knoten der Straßen (nicht der Seitenstraßen) mit
    // mindestens kEndMargin Knoten voraus.
    for (size_t s = 0; s < network_.sections.size(); ++s) {
        const RoadSection& sec = network_.sections[s];
        if (sec.id >= kRouteSections) continue;
        const int count = int(sec.nodes.size());
        for (int side = 0; side < 2; ++side) {
            if (!sec.has_side(side)) continue;
            for (int i = 0; i < count; ++i) {
                const bool margin = side == 0 ? i < count - kEndMargin : i >= kEndMargin;
                if (!margin || !sec.nodes[size_t(i)].traffic_allowed(side)) continue;
                const float d = sec.nodes[size_t(i)].route_distance;
                spots_[side].push_back({reverse_ ? route_.length() - d : d, int(s), i});
            }
        }
    }

    // NOLINTNEXTLINE(bugprone-signed-char-misuse): s8 wie 0x4b3ac0, ein negativer Wert heißt keine Autos
    const int count = info_.traffic_count[2 * level_ + (reverse_ ? 1 : 0)];
    cars_.reserve(size_t((std::max)(count, 0)));
    for (int i = 0; i < count; ++i) {
        TrafficCar car;
        choose_kind(car);
        car.vehicle = std::make_unique<Vehicle>(find_car_info(car_infos, kinds_[size_t(car.kind)].car), collision_);
        // 0x598bf0: auf der Route, sonst an einem Spawnpunkt, sonst gibt es das Auto nicht.
        // Street rules: the other way round.
        const bool placed = street_rules_ ? start_in_side_street(car, grid) || start_anywhere(car, grid)
                                          : start_on_route(car, size_t(i), grid) || start_on_spawn_point(car, grid);
        if (placed) cars_.push_back(std::move(car));
    }
}

// 0x57d000: Gewichtswahl; ein schon vorhandener Typ wird bis zu 100-mal neu gewürfelt. 0x57cfa0: Lack.
void Traffic::choose_kind(TrafficCar& car) {
    float total = 0;
    for (const TrafficKind& k : kinds_) total += k.weight;
    for (int attempt = 0; attempt <= kStartTries; ++attempt) {
        float r = random_.unit() * total;
        size_t pick = 0;
        while (pick + 1 < kinds_.size() && r >= kinds_[pick].weight) r -= kinds_[pick++].weight;
        car.kind = int(pick);
        if (std::none_of(cars_.begin(), cars_.end(), [&](const TrafficCar& c) { return c.kind == car.kind; })) break;
    }
    const std::vector<uint8_t>& paints = kinds_[size_t(car.kind)].paints;
    car.paint = paints[size_t(random_.below(int(paints.size())))];
}

float Traffic::ahead_of(float d) const {
    if (!route_.closed()) return d;
    const float length = route_.length();
    return d - length * std::floor(d / length);
}

float Traffic::race_distance(const LanePath& path) const {
    const float d = path.road_distance(route_.length(), route_.closed());
    return reverse_ ? route_.length() - d : d;
}

float Traffic::section_distance(const RoadSection& s) const {
    const float d = s.nodes[s.nodes.size() / 2].route_distance;  // 0x5ab160
    return reverse_ ? route_.length() - d : d;
}

Traffic::RoadSpot Traffic::nearest_node(Vec3 p) const {
    RoadSpot best;
    float best_distance = 1e30f;
    for (size_t s = 0; s < network_.sections.size(); ++s) {
        const std::vector<RoadNode>& nodes = network_.sections[s].nodes;
        for (size_t k = 0; k < nodes.size(); ++k) {
            const RoadNode& n = nodes[k];
            const float dx = n.position.x - p.x, dy = n.position.y - p.y, dz = n.position.z - p.z;
            const float d = dx * dx + dy * dy + 16.0f * dz * dz;  // andere Ebenen zählen kaum
            if (d < best_distance) best_distance = d, best = {int(s), int(k)};
        }
    }
    return best;
}

// Spur des Spielers im Straßennetz: nächster Knoten, dann die Spur, die seiner Querlage am nächsten liegt.
int Traffic::lane_of(Vec3 p) const {
    const RoadSpot spot = nearest_node(p);
    if (spot.section < 0) return -1;
    const RoadSection* best_section = &network_.sections[size_t(spot.section)];
    const RoadNode* best = &best_section->nodes[size_t(spot.node)];
    const float lateral = (p.x - best->position.x) * best->forward.y - (p.y - best->position.y) * best->forward.x;
    int lane = -1;
    float gap = 1e30f;
    for (int side = 0; side < 2; ++side)
        for (int l = 0; l < kTrafficLanes; ++l) {
            if (!best_section->has_lane(side, l)) continue;
            const float offset = best->lane_offset[size_t(side * kTrafficLanes + l)] * (side ? -1.0f : 1.0f);
            if (std::fabs(lateral - offset) < gap) gap = std::fabs(lateral - offset), lane = l;
        }
    return lane;
}

// The lane pick_lane prefers: only drag races look at the player here (0x599660).
int Traffic::player_lane(const TrafficRacer& player) const {
    return street_rules_ ? -1 : lane_of(player.position);
}

// PickLane 0x599660: zur Hälfte die Spur des Spielers, sonst bis zu zehn zufällige Griffe, sonst die erste.
int Traffic::pick_lane(const RoadSection& s, int side, int player_lane) {
    if (random_.chance(kPlayerLaneShare) && s.has_lane(side, player_lane)) return player_lane;
    for (int i = 0; i < 10; ++i) {
        const int lane = random_.below(kTrafficLanes);
        if (s.has_lane(side, lane)) return lane;
    }
    for (int lane = 0; lane < kTrafficLanes; ++lane)
        if (s.has_lane(side, lane)) return lane;
    return -1;
}

// 0x59b1e0: Verkehr hält nach beiden Seiten Abstand, vor Rennautos wird nur der Platz voraus freigehalten.
bool Traffic::near_traffic(float distance, float spacing, int self) const {
    for (size_t k = 0; k < cars_.size(); ++k)
        if (int(k) != self && cars_[k].state != TrafficState::Parked &&
            std::fabs(route_.wrap_distance(distance, cars_[k].route_distance)) < spacing)
            return true;
    return false;
}

bool Traffic::behind_racer(float distance, float spacing, const std::vector<TrafficRacer>& racers) const {
    for (const TrafficRacer& r : racers) {
        const float d = route_.wrap_distance(distance, r.route_distance);
        if (d > 0 && d < spacing) return true;
    }
    return false;
}

void Traffic::pose(TrafficCar& car) {
    const Vec3 d = car.path.direction();
    car.vehicle->glide(car.path.position(), sim::atan2(d.y, d.x), car.speed);
}

void Traffic::place(TrafficCar& car, const LanePath& path, float speed, int spawn_point) {
    car.path = path;
    car.state = TrafficState::Driving;
    car.speed = car.target = speed;
    car.brake_rate = kBrake;
    car.spawn_point = spawn_point;
    car.at_end = false;
    car.still_for = 0;
    car.cursor.reset();
    car.route_distance = race_distance(path);
    pose(car);
}

void Traffic::park(TrafficCar& car) {
    car.state = TrafficState::Parked;
    car.speed = car.target = 0;
}

// 0x5991a0: Versuch k sucht den ersten erlaubten Knoten hinter (i + k) * Abstand.
bool Traffic::start_on_route(TrafficCar& car, size_t i, const std::vector<TrafficRacer>& grid) {
    const int dir = reverse_ ? 1 : 0;
    const float spacing = info_.traffic_spacing[dir];
    const int player_lane = grid.empty() ? -1 : lane_of(grid[0].position);
    for (int k = 0; k < kStartTries; ++k) {
        int side = random_.chance(kSameSideShare) ? race_side() : 1 - race_side();
        const float target = float(i + size_t(k)) * spacing;
        const Candidate* best = nullptr;
        float best_gap = 1e30f;
        for (const Candidate& c : spots_[side]) {
            const float gap = ahead_of(c.distance - target);
            if (gap > 0 && gap < best_gap) best_gap = gap, best = &c;
        }
        if (!best) continue;
        const RoadSection& section = network_.sections[size_t(best->section)];
        int lane = pick_lane(section, side, player_lane);
        if (lane < 0) side = 1 - side, lane = pick_lane(section, side, player_lane);  // 0x5995e0
        if (lane < 0) continue;
        // 0x59aa60: Sperrzone am Start, Abstand zu Verkehr und Rennautos.
        if (!info_.traffic_no_start_gap[dir] &&
            std::fabs(route_.wrap_distance(best->distance, start_distance_)) < info_.traffic_start_gap[dir])
            continue;
        if (near_traffic(best->distance, spacing, -1) || behind_racer(best->distance, spacing, grid)) continue;
        const LanePath path(network_, best->section, best->node, side, lane);
        if (path.ended()) continue;
        place(car, path, lane_speed(section.nodes[size_t(best->node)].speed(side, lane)), -1);
        return true;
    }
    return false;
}

// 0x598c80: Spawnpunkt, wenn die Route keinen Platz hat. Sperrzone und Abstand wie oben (vereinfacht).
bool Traffic::start_on_spawn_point(TrafficCar& car, const std::vector<TrafficRacer>& grid) {
    const int dir = reverse_ ? 1 : 0;
    if (network_.spawn_points.empty()) return false;
    for (int k = 0; k < kStartTries; ++k) {
        const int side = random_.chance(kSameSideShare) ? 1 : 0;
        const int index = random_.below(int(network_.spawn_points.size()));
        const TrafficSpawnPoint& p = network_.spawn_points[size_t(index)];
        if (!p.usable(level_, dir, side)) continue;
        const RoadSection& section = *network_.section(p.section);
        const int lane = pick_lane(section, side, -1);
        if (lane < 0) continue;
        const float d = section_distance(section);
        if (std::fabs(route_.wrap_distance(d, start_distance_)) < info_.traffic_start_gap[dir]) continue;
        if (near_traffic(d, info_.traffic_spacing[dir], -1) || behind_racer(d, info_.traffic_spacing[dir], grid))
            continue;
        LanePath path(network_, network_.section_index[size_t(p.section)], p.node[side], side, lane);
        path.advance((std::max)(0.0f, side == 0 ? p.along[side] : -p.along[side]));
        if (path.ended()) continue;
        const float mph = p.speed_mph[size_t(2 * level_ + dir)] * kMph;
        place(car, path, (std::min)(mph, lane_speed(path.speed_limit())), index);
        return true;
    }
    return false;
}

// 0x5988c0, 0x598a50.
bool Traffic::needs_move(const TrafficCar& car, const TrafficRacer& player) const {
    if (car.state == TrafficState::Parked) return true;
    const float d = route_.wrap_distance(car.route_distance, player.route_distance);
    const float player_speed = sim::hypot(player.velocity.x, player.velocity.y);
    if (car.spawn_point >= 0) {
        // Am Ende der Querstraße, sobald kein langsamer Spieler in der Nähe ist; sonst erst weit weg.
        if (car.at_end && !(player_speed < kSlowPlayer && std::fabs(d) < kSlowPlayerRange)) return true;
        return std::fabs(d) >= kPlayerGap;
    }
    const bool same = car.path.side() == race_side();
    const float faster = car.speed - player_speed;
    const bool passed = d > 0 ? same && faster > 0 : !same || faster < 0;
    return passed && std::fabs(d) >= kPlayerGap;
}

// 0x59b3e0: Abstand aus der Dichtezone, in der der Spieler steht; sonst setzt die Route nichts nach.
float Traffic::zone_spacing(const TrafficRacer& player) {
    const int dir = reverse_ ? 1 : 0;
    for (const TrackZone& z : zones_) {
        float lo = 0, hi = 0;
        if (!(z.selector == -1 || z.selector == dir) || !z.contains(player.position.x, player.position.y) ||
            !z.traffic_spacing(level_, lo, hi))
            continue;
        // 0x59b8d0: ein stehendes Auto in der Nähe sperrt das Nachsetzen.
        for (const TrafficCar& c : cars_)
            if (c.state != TrafficState::Parked && c.speed < kStandingCar &&
                std::fabs(route_.wrap_distance(c.route_distance, player.route_distance)) < kPlayerGap)
                return kNoSpacing;
        return lo + random_.unit() * (hi - lo);
    }
    return kNoSpacing;
}

// 0x599c80, 0x599fc0: ein Spawnpunkt, dessen Querstraße im Fenster vor dem Spieler liegt.
bool Traffic::move_to_spawn_point(size_t i, const TrafficRacer& player) {
    const int dir = reverse_ ? 1 : 0;
    const int side = random_.chance(kSameSideShare) ? 1 : 0;
    const float speed = sim::hypot(player.velocity.x, player.velocity.y);
    const bool fast = speed >= kSlowPlayer;
    // Das Spiel misst die Lage vor dem Verschieben der Fenstergrenzen (0x59a122..0x59a175): Das Fenster beginnt also
    // am Spieler und ist so lang wie Ende minus Anfang. Bei langsamem Spieler 60 m davor bis 60 m dahinter.
    const float base = player.route_distance - (fast ? 0.0f : kWindowSlow);
    std::vector<int> candidates;
    for (size_t k = 0; k < network_.spawn_points.size(); ++k) {
        const TrafficSpawnPoint& p = network_.spawn_points[k];
        if (!p.usable(level_, dir, side)) continue;
        const size_t field = size_t(2 * level_ + dir);
        const float width = fast ? (std::max)(speed * p.window_end[field], kWindowEndMin) -
                                       (std::max)(speed * p.window_begin[field], kWindowBeginMin)
                                 : 2.0f * kWindowSlow;
        const float d = route_.wrap_distance(section_distance(*network_.section(p.section)), base);
        if (d > 0 && d < width) candidates.push_back(int(k));
    }
    if (candidates.empty()) return false;
    const int index = candidates[size_t(random_.below(int(candidates.size())))];
    const TrafficSpawnPoint& p = network_.spawn_points[size_t(index)];
    const RoadSection& section = *network_.section(p.section);
    // Steht der Spieler langsam in der Nähe, kommt das Auto vom Ende der Querstraße her (0x5ab210).
    const int node = fast ? p.node[side] : (side == 0 ? 0 : int(section.nodes.size()) - 1);
    const int lane = pick_lane(section, side, player_lane(player));
    if (lane < 0) return false;
    LanePath path(network_, network_.section_index[size_t(p.section)], node, side, lane);
    if (fast) path.advance((std::max)(0.0f, side == 0 ? p.along[side] : -p.along[side]));
    if (path.ended()) return false;
    const size_t field = size_t(2 * level_ + dir);
    const float gap = p.gap_min[field] + random_.unit() * (p.gap_max[field] - p.gap_min[field]);
    const Vec3 where = path.position();
    for (size_t k = 0; k < cars_.size(); ++k) {  // 0x59afa0: Abstand zu Autos der Querstraße in dieser Richtung
        const TrafficCar& c = cars_[k];
        if (k != i && c.state != TrafficState::Parked && c.path.section().id == p.section && c.path.side() == side &&
            flat_distance(c.vehicle->position(), where) < gap)
            return false;
    }
    TrafficCar& car = cars_[i];
    car.paint = kinds_[size_t(car.kind)].paints[size_t(random_.below(int(kinds_[size_t(car.kind)].paints.size())))];
    place(car, path, (std::min)(p.speed_mph[field] * kMph, lane_speed(path.speed_limit())), index);
    return true;
}

// 0x5999c0: erster erlaubte Knoten ab 250 m vor dem Spieler.
bool Traffic::move_to_route(size_t i, const std::vector<TrafficRacer>& racers, float spacing) {
    const TrafficRacer& player = racers[0];
    int side = random_.chance(kSameSideShare) ? race_side() : 1 - race_side();
    const Candidate* best = nullptr;
    float best_gap = 1e30f;
    for (const Candidate& c : spots_[side]) {
        const float gap = ahead_of(c.distance - player.route_distance - kPlayerGap);
        if (gap > 0 && gap < best_gap) best_gap = gap, best = &c;
    }
    if (!best) return false;
    if (std::fabs(route_.wrap_distance(best->distance, player.route_distance)) < kPlayerGap) return false;
    if (near_traffic(best->distance, spacing, int(i)) || behind_racer(best->distance, spacing, racers)) return false;
    const RoadSection& section = network_.sections[size_t(best->section)];
    const int player_lane = lane_of(player.position);
    int lane = pick_lane(section, side, player_lane);
    if (lane < 0) side = 1 - side, lane = pick_lane(section, side, player_lane);
    if (lane < 0) return false;
    const LanePath path(network_, best->section, best->node, side, lane);
    if (path.ended()) return false;
    TrafficCar& car = cars_[i];
    car.paint = kinds_[size_t(car.kind)].paints[size_t(random_.below(int(kinds_[size_t(car.kind)].paints.size())))];
    place(car, path, lane_speed(section.nodes[size_t(best->node)].speed(side, lane)), -1);
    return true;
}

// TrafficTeleporter::DoTimestep 0x598600, 0x599830.
void Traffic::teleport(const std::vector<TrafficRacer>& racers) {
    const TrafficRacer& player = racers[0];
    const float spacing = zone_spacing(player);
    const float share = sim::hypot(player.velocity.x, player.velocity.y) < kSlowPlayer ? kSlowSpawnShare : 1.0f;
    int moved = 0;
    const size_t count = cars_.size();
    const int limit = street_rules_ ? 1 : kMovesPerTick;
    for (size_t step = 0; step < count && moved < limit; ++step) {
        const size_t i = teleport_next_ = (teleport_next_ + 1) % count;
        if (!needs_move(cars_[i], player)) continue;
        ++moved;
        if ((random_.chance(share) && move_to_spawn_point(i, player)) ||
            (street_rules_ ? move_along_road(i, racers, spacing) : move_to_route(i, racers, spacing)))
            ++teleports_;
        else
            park(cars_[i]);
    }
}

void Traffic::blockers(size_t self, const std::vector<TrafficRacer>& racers, std::vector<Blocker>& out) const {
    out.clear();
    for (const TrafficRacer& r : racers) {
        if (cars_[self].spawn_point >= 0 && sim::hypot(r.velocity.x, r.velocity.y) > kAmbientIgnores) continue;
        out.push_back({r.position, r.velocity, r.half_length, r.half_width, true, -1});
    }
    for (size_t k = 0; k < cars_.size(); ++k) {
        const TrafficCar& c = cars_[k];
        if (k == self || c.state == TrafficState::Parked) continue;
        const Vec3 size = c.vehicle->info().dimensions;
        out.push_back({c.vehicle->position(), c.vehicle->velocity(), size.x * 0.5f, size.y * 0.5f, false, int(k)});
    }
}

// 0x453920, 0x44f470: nur Autos voraus, deren Querlage sich mit der eigenen Spur überschneidet.
Traffic::Ahead Traffic::look(const LanePath& path, float half_length, float half_width, float range,
                             const std::vector<Blocker>& list) const {
    constexpr int kMaxSamples = 32;
    Vec3 samples[kMaxSamples];
    int count = 0;
    LanePath probe = path;
    samples[count++] = probe.position();
    while (count < kMaxSamples && float(count - 1) * kLookStep < range && probe.advance(kLookStep))
        samples[count++] = probe.position();
    Ahead out;
    const Vec3 forward = path.direction();
    const Vec3 here = samples[0];
    for (const Blocker& b : list) {
        const Vec3 rel = b.position - here;
        if (std::fabs(rel.z) > 4.0f || rel.x * rel.x + rel.y * rel.y > (range + 10.0f) * (range + 10.0f)) continue;
        if (rel.x * forward.x + rel.y * forward.y <= 0) continue;  // hinter oder neben ihm
        float walked = 0;
        for (int k = 0; k + 1 < count; ++k) {
            const float sx = samples[k + 1].x - samples[k].x, sy = samples[k + 1].y - samples[k].y;
            const float len = sim::hypot(sx, sy);
            if (len < 0.01f) continue;
            const float dx = sx / len, dy = sy / len;
            const float t =
                std::clamp((b.position.x - samples[k].x) * dx + (b.position.y - samples[k].y) * dy, 0.0f, len);
            const float px = b.position.x - samples[k].x - dx * t, py = b.position.y - samples[k].y - dy * t;
            if (sim::hypot(px, py) < kLaneMargin + half_width + b.half_width) {
                const float gap = walked + t - half_length - b.half_length;  // Stoßstange zu Stoßstange
                if (!out.found || gap < out.gap) {
                    out.found = true;
                    out.gap = gap;
                    out.speed = b.velocity.x * dx + b.velocity.y * dy;
                    out.side = px * dy - py * dx;
                }
                break;
            }
            walked += len;
        }
    }
    return out;
}

// Vorfahrt vereinfacht (eigene Regel): Wer zuerst innerhalb 30 m ist, fährt; die andere Straße wartet.
void Traffic::yield_at_junction(size_t i) {
    TrafficCar& car = cars_[i];
    LanePath probe = car.path;
    float distance = 0;
    while (distance < kJunctionRange) {
        const RoadNode& node = probe.next_section().nodes[size_t(probe.next_node())];
        distance += probe.to_next();
        const int j = node.junction();
        if (j < int(junction_holder_.size()) && distance <= kJunctionRange) {
            int& holder = junction_holder_[size_t(j)];
            if (holder >= 0 &&
                (cars_[size_t(holder)].state != TrafficState::Driving ||
                 flat_distance(cars_[size_t(holder)].vehicle->position(), node.position) > kJunctionRange + 5.0f))
                holder = -1;
            if (holder < 0) holder = int(i);
            if (cars_[size_t(holder)].path.section().id != car.path.section().id) {
                if (distance > kJunctionStop) {
                    car.target = (std::min)(car.target, kBrakeSpeed);
                } else {
                    car.target = 0;
                    car.brake_rate = kHardBrake;
                }
            }
            return;
        }
        if (!probe.advance(probe.to_next() + 0.01f)) return;
    }
}

// Ein Denkschritt: Zieltempo 0x583910, Hindernis 0x453c60.
void Traffic::think(size_t i, const std::vector<TrafficRacer>& racers) {
    TrafficCar& car = cars_[i];
    LanePath ahead = car.path;
    ahead.advance((std::max)(kAheadTime * car.speed, kAheadMin));
    car.target = (std::min)({kCruise, lane_speed(car.path.speed_limit()), lane_speed(ahead.speed_limit())});
    car.brake_rate = kBrake;
    if (car.at_end) {
        car.target = 0;
        return;
    }
    blockers(i, racers, blockers_);
    const Vec3 size = car.vehicle->info().dimensions;
    const float range = (std::max)(kLookRange, car.speed * kLookSeconds);
    const Ahead found = look(car.path, size.x * 0.5f, size.y * 0.5f, range, blockers_);
    const float closing = car.speed - found.speed;
    if (found.found && (closing > 0.5f || found.gap < kStopRange)) {
        bool changed = false;
        if (closing <= kMaxClosing) {
            // Spuren eins und zwei daneben, zuerst die vom Hindernis weg (0x453d8f).
            const int away = found.side > 0 ? -1 : 1;
            for (const int step : {away, -away, 2 * away, -2 * away}) {
                LanePath other = car.path;
                if (!other.change_lane(car.path.lane() + step)) continue;
                other.settle();
                if (look(other, size.x * 0.5f, size.y * 0.5f, range, blockers_).found) continue;
                changed = car.path.change_lane(car.path.lane() + step);
                break;
            }
        }
        if (!changed) {
            if (found.gap <= kStopRange) {
                car.target = (std::min)(car.target, (std::max)(0.0f, found.speed - 3.0f));
                car.brake_rate = kHardBrake;
            } else if (found.gap <= kBrakeRange) {
                car.target = (std::min)(car.target, (std::max)(kBrakeSpeed, found.speed));
                car.brake_rate = kHardBrake;
            }
        }
    }
    yield_at_junction(i);
}

void Traffic::drive(size_t i, float dt) {
    TrafficCar& car = cars_[i];
    if (car.at_end) car.target = 0;
    if (car.speed < car.target)
        car.speed = (std::min)(car.target, car.speed + kAccel * dt);
    else
        car.speed = (std::max)(car.target, car.speed - car.brake_rate * dt);
    if (car.speed > 0 && !car.path.advance(car.speed * dt, &random_)) {
        park(car);  // Straßenende
        return;
    }
    // Querstraße: am Knoten der Gegenseite ist Schluss (0x5835f0).
    if (car.spawn_point >= 0 && !car.at_end) {
        const TrafficSpawnPoint& p = network_.spawn_points[size_t(car.spawn_point)];
        const RoadSection& section = car.path.section();
        if (section.id == p.section) {
            const int last = p.node[1] >= 0 ? p.node[1] : int(section.nodes.size()) - 2;
            const int first = (std::max)(1, int(p.node[0]));
            car.at_end = car.path.side() == 0 ? car.path.node() >= last : car.path.node() <= first;
        }
    }
    car.wheel_angle += car.speed * dt / kWheelRadius;
    car.route_distance = race_distance(car.path);
    pose(car);
}

// Nach einem Treffer: ausrollen mit Vollbremse und Wandkontakt, im Stand ruht die Fahrphysik.
void Traffic::roll(TrafficCar& car, float dt) {
    if (car.still_for > kSettle) return;
    Vehicle& v = *car.vehicle;
    VehicleControls c;
    // Bremse im Stand würde den Rückwärtsgang einlegen (0x461a60), dann hält die Handbremse.
    if (v.forward_speed() > 2.0f)
        c.brake = 1;
    else
        c.handbrake = 1;
    v.step(c, dt);
    resolve_wall_contacts(collision_, v, contacts_, wall_contacts_);
    car.speed = v.speed();
    car.still_for = car.speed < 0.3f ? car.still_for + dt : 0.0f;
    if (v.velocity().z < -kFallSpeed && v.wheels_on_ground() == 0) {
        park(car);
        return;
    }
    // Strecke aus der Lage: nächster Punkt der Route.
    car.route_distance = car.cursor.update(route_, v.position()).distance;
}

void Traffic::step(float dt, const std::vector<TrafficRacer>& racers, bool running) {
    if (cars_.empty() || racers.empty()) return;
    if (running) {
        teleport_timer_ -= dt;
        if (teleport_timer_ <= 0) {
            teleport_timer_ += street_rules_ ? kStreetPeriod : kTeleportPeriod;
            teleport(racers);
        }
        // 0x583350: höchstens ein Auto je Schritt, jeden zweiten Schritt, reihum.
        think_step_ = !think_step_;
        if (think_step_) {
            think_next_ = (think_next_ + 1) % cars_.size();
            if (cars_[think_next_].state == TrafficState::Driving) think(think_next_, racers);
        }
    }
    for (size_t i = 0; i < cars_.size(); ++i) {
        TrafficCar& car = cars_[i];
        if (car.state == TrafficState::Driving && running)
            drive(i, dt);
        else if (car.state == TrafficState::Hit)
            roll(car, dt);
    }
    // Getroffene Autos stoßen auch den übrigen Verkehr an.
    for (size_t i = 0; i < cars_.size(); ++i) {
        if (cars_[i].state != TrafficState::Hit || cars_[i].still_for > kSettle) continue;
        for (size_t k = 0; k < cars_.size(); ++k) {
            TrafficCar& other = cars_[k];
            if (k == i || other.state == TrafficState::Parked ||
                flat_distance(cars_[i].vehicle->position(), other.vehicle->position()) > 7.0f ||
                std::fabs(cars_[i].vehicle->position().z - other.vehicle->position().z) > 4.0f)
                continue;
            if (Vehicle::collide(*cars_[i].vehicle, *other.vehicle)) {
                other.state = TrafficState::Hit;
                other.still_for = 0;
            }
        }
    }
}

bool Traffic::collide(Vehicle& racer, float* impulse) {
    bool touched = false;
    if (impulse) *impulse = 0;
    for (TrafficCar& car : cars_) {
        if (car.state == TrafficState::Parked) continue;
        const Vec3 d = car.vehicle->position() - racer.position();
        const float reach = (racer.info().dimensions.x + car.vehicle->info().dimensions.x) * 0.5f + 1.0f;
        if (d.x * d.x + d.y * d.y > reach * reach || std::fabs(d.z) > 4.0f) continue;
        float j = 0;
        if (!Vehicle::collide(racer, *car.vehicle, &j)) continue;
        touched = true;
        if (impulse) *impulse = (std::max)(*impulse, j);
        if (car.state != TrafficState::Hit) ++hits_;
        car.state = TrafficState::Hit;
        car.still_for = 0;
    }
    return touched;
}

void Traffic::clear_around(Vec3 p, float radius) {
    for (TrafficCar& car : cars_)
        if (car.state != TrafficState::Parked && flat_distance(car.vehicle->position(), p) < radius) park(car);
}

void Traffic::obstacles(std::vector<RoadObstacle>& out) {
    out.clear();
    for (TrafficCar& car : cars_) {
        if (car.state == TrafficState::Parked) continue;
        const Vehicle& v = *car.vehicle;
        const RouteSample s = car.cursor.update(route_, v.position());
        if (s.off_route > 60.0f) continue;
        const Vec3 across = lateral_axis(s.tangent);
        const Vec3 f = v.forward();
        const float along = std::fabs(f.x * s.tangent.x + f.y * s.tangent.y);
        const float sideways = std::fabs(f.x * across.x + f.y * across.y);
        const float hl = v.info().dimensions.x * 0.5f, hw = v.info().dimensions.y * 0.5f;
        RoadObstacle o;
        o.distance = s.distance;
        o.lateral = s.lateral;
        o.speed = v.velocity().x * s.tangent.x + v.velocity().y * s.tangent.y;
        o.lateral_speed = v.velocity().x * across.x + v.velocity().y * across.y;
        o.half_length = along * hl + sideways * hw;
        o.half_width = sideways * hl + along * hw;
        o.height = v.position().z;
        out.push_back(o);
    }
}

Mat4 Traffic::world_matrix(size_t i) const {
    const TrafficCar& car = cars_.at(i);
    if (car.state != TrafficState::Driving) return car.vehicle->world_matrix();
    const Vec3 d = car.path.direction();
    const Vec3 forward = normalize({d.x, d.y, car.path.slope()});
    const Vec3 left = normalize(cross({0, 0, 1}, forward));
    const Vec3 up = cross(forward, left);
    const Vec3 rows[4] = {forward, left, up, car.vehicle->position()};
    Mat4 m = Mat4::identity();
    for (int r = 0; r < 4; ++r) {
        m.m[r][0] = rows[r].x;
        m.m[r][1] = rows[r].y;
        m.m[r][2] = rows[r].z;
    }
    return m;
}

void Traffic::put(size_t i, int section_id, int node, int side, int lane, float speed) {
    const LanePath path(network_, network_.section_index.at(size_t(section_id)), node, side, lane);
    place(cars_.at(i), path, speed, -1);
}

}  // namespace nfsu
