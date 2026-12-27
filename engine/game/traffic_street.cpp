// Traffic: how cars are placed in every race without drag (docs/module-traffic.md, "Street rules"). Written after
// Speed.exe 1.4: start 0x598c80 and 0x598fb0, moving on 0x59a2c0, checks 0x59aa60, 0x59ad90, 0x59b130, 0x59b1e0.
#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "game/traffic.h"

namespace nfsu {
namespace {

constexpr int kStartTries = 100;         // 0x598fb0, 0x598c80
constexpr int kRoadSections = 100;       // 0x59b2c0: section ids below, side streets above
constexpr float kSideShare = 0.5f;       // [0x78a304], 0x6b5a44
constexpr float kPlayerGap = 250.0f;     // 0x6b5a38
constexpr float kFarthest = 500.0f;      // 0x6b5a3c
constexpr float kSlowPlayer = 24.5865f;  // 0x6cc988: 55 mph, also the fastest start speed
constexpr float kMph = 0.447f;           // 0x6cc7a0
constexpr float kNoLaneSpeed = 6.0f;     // own value: lane speed 0 in the data
constexpr float kNoSpacing = 99999.0f;   // 0x59b3e0: no density zone
constexpr float kWalkStep = 20.0f;       // own value: LanePath::advance passes a limited number of nodes per call

float lane_speed(float v) {
    return v > 0 ? v : kNoLaneSpeed;
}

bool walk(LanePath& path, float meters) {
    while (meters > 0) {
        if (!path.advance((std::min)(meters, kWalkStep))) return false;
        meters -= kWalkStep;
    }
    return true;
}

}  // namespace

// 0x598c80: a random usable side street, on a random node between its start node and its middle (0x598f00). The
// distance to other cars is the straight line (0x59b130).
bool Traffic::start_in_side_street(TrafficCar& car, const std::vector<TrafficRacer>& grid) {
    const int dir = reverse_ ? 1 : 0;
    const float spacing = info_.traffic_spacing[dir];
    std::vector<int> usable[2];
    for (size_t k = 0; k < network_.spawn_points.size(); ++k)
        for (int side = 0; side < 2; ++side)
            if (network_.spawn_points[k].usable(level_, dir, side)) usable[side].push_back(int(k));
    for (int k = 0; k < kStartTries; ++k) {
        const int side = random_.chance(kSideShare) ? 1 : 0;
        if (usable[side].empty()) continue;
        const int index = usable[side][size_t(random_.below(int(usable[side].size())))];
        const TrafficSpawnPoint& p = network_.spawn_points[size_t(index)];
        const RoadSection& section = *network_.section(p.section);
        const int lane = pick_lane(section, side, -1);
        if (lane < 0) continue;
        const int middle = (int(section.nodes.size()) - 1) / 2;
        const int first = (std::min)(int(p.node[side]), middle), last = (std::max)(int(p.node[side]), middle);
        const LanePath path(network_, network_.section_index[size_t(p.section)], first + random_.below(last - first),
                            side, lane);
        if (path.ended()) continue;
        const Vec3 at = path.position();
        const auto close = [&](Vec3 other) {
            const Vec3 d = other - at;
            return dot(d, d) < spacing * spacing;
        };
        if (std::any_of(grid.begin(), grid.end(), [&](const TrafficRacer& r) { return close(r.position); }) ||
            std::any_of(cars_.begin(), cars_.end(), [&](const TrafficCar& c) { return close(c.vehicle->position()); }))
            continue;
        place(car, path, (std::min)(p.speed_mph[size_t(2 * level_ + dir)] * kMph, lane_speed(path.speed_limit())),
              index);
        return true;
    }
    return false;
}

// 0x598fb0: any node of the roads, every one with the same chance (0x59b2c0), where traffic may stand in both
// directions.
bool Traffic::start_anywhere(TrafficCar& car, const std::vector<TrafficRacer>& grid) {
    const int dir = reverse_ ? 1 : 0;
    const float spacing = info_.traffic_spacing[dir];
    for (int k = 0; k < kStartTries; ++k) {
        int side = random_.chance(kSideShare) ? race_side() : 1 - race_side();
        const auto on_side = [&](const RoadSection& s) { return s.id < kRoadSections && s.has_side(side); };
        int total = 0;
        for (const RoadSection& s : network_.sections) total += on_side(s) ? int(s.nodes.size()) : 0;
        if (total == 0) continue;
        int node = random_.below(total);
        size_t index = 0;
        for (;; ++index) {
            const RoadSection& s = network_.sections[index];
            if (!on_side(s)) continue;
            if (node < int(s.nodes.size())) break;
            node -= int(s.nodes.size());
        }
        const RoadSection& section = network_.sections[index];
        const RoadNode& at = section.nodes[size_t(node)];
        if (!at.traffic_allowed(0) || !at.traffic_allowed(1) || node > int(section.nodes.size()) - 2) continue;
        const float distance = reverse_ ? route_.length() - at.route_distance : at.route_distance;
        if (!info_.traffic_no_start_gap[dir] &&
            std::fabs(route_.wrap_distance(distance, start_distance_)) < info_.traffic_start_gap[dir])
            continue;
        if (near_traffic(distance, spacing, -1) || behind_racer(distance, spacing, grid)) continue;
        const int lane = pick_lane(section, side, -1);
        if (lane < 0) continue;
        const LanePath path(network_, int(index), node, side, lane);
        if (path.ended()) continue;
        place(car, path, lane_speed(at.speed(side, lane)), -1);
        return true;
    }
    return false;
}

// 0x59a2c0: follows the road from the player for 250 m, then on in steps of the spacing until a place is free. Half of
// the time a slow player gets the car from behind, a player going the wrong way always. The branches at road ends are
// those of LanePath (the original walks with 0x4563d0, not read completely).
bool Traffic::move_along_road(size_t i, const std::vector<TrafficRacer>& racers, float spacing) {
    const TrafficRacer& player = racers[0];
    TrafficCar& car = cars_[i];
    const int side = random_.chance(kSideShare) ? race_side() : 1 - race_side();
    bool forward = !reverse_;  // along the node order
    if (sim::hypot(player.velocity.x, player.velocity.y) < kSlowPlayer) {
        if (random_.chance(kSideShare)) forward = !forward;
    } else if (player.wrong_way) {
        forward = !forward;
    }
    const RoadSpot spot = nearest_node(player.position);
    if (spot.section < 0) return false;
    LanePath road(network_, spot.section, spot.node, forward ? 0 : 1, 0);
    if (!walk(road, kPlayerGap)) return false;
    // Distance to the player along the node order.
    const auto from_player = [&](float race_distance) {
        const float d = route_.wrap_distance(race_distance, player.route_distance);
        return reverse_ ? -d : d;
    };
    const float before = from_player(car.route_distance);
    for (float walked = kPlayerGap; walked < route_.length();) {
        const RoadSection& section = road.section();
        const int node = road.node();
        const RoadNode& at = section.nodes[size_t(node)];
        const float distance = reverse_ ? route_.length() - at.route_distance : at.route_distance;
        const float now = from_player(distance);
        if (now > kFarthest) return false;
        int lane_side = side, lane = pick_lane(section, side, -1);
        if (lane < 0) lane_side = 1 - side, lane = pick_lane(section, lane_side, -1);  // 0x5995e0
        const bool near_player = std::any_of(racers.begin(), racers.end(), [&](const TrafficRacer& r) {
            return std::fabs(route_.wrap_distance(distance, r.route_distance)) < kPlayerGap;
        });
        if (lane >= 0 && at.traffic_allowed(side) && !near_player && !near_traffic(distance, spacing, int(i)) &&
            !behind_racer(distance, spacing, racers)) {
            // A car on the road only moves closer to the player on its side.
            if (car.state != TrafficState::Parked &&
                (forward ? before > 0 && now > before : before < 0 && now < before))
                return false;
            const int index = network_.section_index[size_t(section.id)];
            const LanePath path(network_, index, node, lane_side, lane);
            if (path.ended()) return false;
            const std::vector<uint8_t>& paints = kinds_[size_t(car.kind)].paints;
            car.paint = paints[size_t(random_.below(int(paints.size())))];
            place(car, path, (std::min)(kSlowPlayer, lane_speed(at.speed(lane_side, lane))), -1);
            return true;
        }
        if (spacing >= kNoSpacing) return false;  // the next step would leave every track
        // At least one node further, each try twice as far.
        float step = (std::max)({spacing, road.to_next(), 1.0f});
        const RoadSection* const old = &section;
        while (&road.section() == old && road.node() == node) {
            if (!walk(road, step)) return false;
            walked += step;
            step *= 2;
        }
    }
    return false;
}

}  // namespace nfsu
