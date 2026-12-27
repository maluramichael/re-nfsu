#include "game/traffic_junctions.h"

#include <algorithm>

namespace nfsu {
namespace {

constexpr float kStopLine = 12.0f;       // 0x6b5914: m before the edge of the other road, also the release distance
constexpr float kGap = 3.0f;             // 0x6b5918: s the second road needs before the next car of the first one
constexpr float kNever = 99999.0f;       // 0x6cc798
constexpr float kStanding = 0.001f;      // 0x6cc8bc, m/s
constexpr float kSightTime = 4.0f;       // 0x6b5b90: length of the planned path in seconds, at least kSightMin
constexpr float kSightMin = 50.0f;       // 0x700680
constexpr int kSightNodesMin = 10;       // 0x5a58d0
constexpr int kSightNodesMax = 40;       // 0x5a58d0
constexpr float kNodeStep = 0.01f;       // own value: onto the segment behind a node
constexpr float kCrestTime = 1.3f;       // 0x6b5ba0
constexpr float kCrestSightMin = 20.0f;  // 0x6b5ba4
constexpr float kCrestDrop = -0.1f;      // 0x6b5ba8: change of the slope from one node to the next
constexpr float kCrestSpeed = 10.0f;     // 0x6b5bac, m/s
constexpr float kCrestNear = 10.0f;      // 0x6f0908: from here on kCrestSpeed
constexpr float kCrestFar = 40.0f;       // 0x6f0910: up to here cruise

const RoadNode& next_node(const LanePath& path) {
    return path.next_section().nodes[size_t(path.next_node())];
}

// Onto the next segment. Adds the metres to walked, false at the end of the road.
bool next_segment(LanePath& path, float& walked) {
    const float step = path.to_next() + kNodeStep;
    walked += step;
    return path.advance(step);
}

// The way of a car starts at the node closest to it (0x44cfd7, 0x5a67d0): from the middle of a segment on that is the
// next one. Returns the metres from the car to that node and moves path onto its segment.
float to_closest_node(LanePath& path) {
    if (path.since_node() <= path.to_next()) return -path.since_node();
    const float ahead = path.to_next();
    float walked = 0;
    next_segment(path, walked);
    return ahead;
}

int road_of(const RoadJunction& junction, int section_id) {
    for (int road = 0; road < 2; ++road)
        if (int(junction.section[road]) == section_id) return road;
    return -1;
}

}  // namespace

TrafficJunctions::TrafficJunctions(const RoadNetwork& network) : network_(network), holder_(network.junctions.size()) {}

// 0x5aab20: how far the other road reaches from the junction node towards a car that comes on this road.
float TrafficJunctions::road_edge(const RoadJunction& junction, int road, int side) const {
    const auto node = [&](int r) -> const RoadNode& {
        return network_.section(junction.section[r])->nodes[size_t(junction.node[r])];
    };
    const RoadNode& own = node(road);
    const RoadNode& other = node(1 - road);
    const Vec3 travel = own.travel(side);
    const auto along = [&](float across) {
        const float x = other.position.x + other.forward.y * across - own.position.x;
        const float y = other.position.y - other.forward.x * across - own.position.y;
        return x * travel.x + y * travel.y;
    };
    return -(std::min)(along(-other.width_left), along(other.width_right));
}

std::optional<JunctionApproach> TrafficJunctions::approach(const LanePath& path, float speed, float half_length) const {
    const float sight = (std::max)(kSightTime * speed, kSightMin);
    LanePath probe = path;
    float to_node = to_closest_node(probe);
    float walked = to_node + probe.since_node();  // from the car to the probe
    const RoadNode* node = &probe.section().nodes[size_t(probe.node())];
    int section_id = probe.section().id;
    for (int count = 0; count < kSightNodesMax && (count < kSightNodesMin || to_node <= sight); ++count) {
        const int index = node->junction();
        if (index < int(network_.junctions.size())) {
            const RoadJunction& junction = network_.junctions[size_t(index)];
            const int road = road_of(junction, section_id);
            if (road < 0) return std::nullopt;
            const float edge = road_edge(junction, road, path.side());
            return JunctionApproach{index, road, to_node - edge - kStopLine - half_length};
        }
        if (probe.ended()) break;
        node = &next_node(probe);
        section_id = probe.next_section().id;
        to_node = walked + probe.to_next();
        next_segment(probe, walked);
    }
    return std::nullopt;
}

void TrafficJunctions::enter(size_t car, const JunctionApproach& approach, float speed) {
    if (car >= entries_.size()) entries_.resize(car + 1);
    float arrival = 0;
    if (approach.distance > 0) arrival = speed > kStanding ? approach.distance / speed : kNever;
    entries_[car] = Entry{approach.junction, approach.road, approach.distance, arrival, speed};
}

void TrafficJunctions::leave(size_t car) {
    if (car < entries_.size()) entries_[car].reset();
}

// 0x5aae80: time of the car that is nearest to the stop line of this road.
float TrafficJunctions::first_arrival(int junction, int road) const {
    const Entry* nearest = nullptr;
    for (const std::optional<Entry>& e : entries_)
        if (e && e->junction == junction && e->road == road && (!nearest || e->distance < nearest->distance))
            nearest = &*e;
    return nearest ? nearest->arrival : kNever;
}

bool TrafficJunctions::everybody_stands(int junction, int road) const {
    return std::none_of(entries_.begin(), entries_.end(), [&](const std::optional<Entry>& e) {
        return e && e->junction == junction && e->road == road && e->speed > kStanding;
    });
}

bool TrafficJunctions::may_pass(const JunctionApproach& approach) {
    // Own rule: a car whose front is on the other road already drives on when everybody on that road stands. The
    // original stops it there (0x454490), and where two junctions follow each other closely both roads wait for each
    // other.
    if (approach.distance < -kStopLine && everybody_stands(approach.junction, 1 - approach.road)) return true;
    std::optional<int>& holder = holder_[size_t(approach.junction)];
    if (!holder && (approach.road == 0 || first_arrival(approach.junction, 0) >= kGap)) holder = approach.road;
    return holder == approach.road;
}

void TrafficJunctions::release() {
    for (size_t j = 0; j < holder_.size(); ++j)
        if (std::none_of(entries_.begin(), entries_.end(), [&](const std::optional<Entry>& e) {
                return e && e->junction == int(j) && e->road == holder_[j] && e->distance < kStopLine;
            }))
            holder_[j].reset();
}

bool TrafficJunctions::crossing(size_t a, size_t b) const {
    if (a >= entries_.size() || b >= entries_.size()) return false;
    const std::optional<Entry>& x = entries_[a];
    const std::optional<Entry>& y = entries_[b];
    return x && y && x->junction == y->junction && x->road != y->road && x->distance >= 0 && y->distance >= 0;
}

// 0x5a6bc0 compares the slopes of neighbouring nodes from the closest node on, distances count from there.
float crest_speed(const LanePath& path, float speed, float cruise) {
    const float sight = (std::max)(kCrestTime * speed, kCrestSightMin);
    const int side = path.side();
    LanePath probe = path;
    to_closest_node(probe);
    float slope = probe.section().nodes[size_t(probe.node())].slope[side];
    float sharpest = 0, crest = 0, at = 0, walked = probe.since_node();
    while (at <= sight && !probe.ended()) {
        const float next = next_node(probe).slope[side];
        if (next - slope < sharpest) sharpest = next - slope, crest = at;
        slope = next;
        at = walked + probe.to_next();
        next_segment(probe, walked);
    }
    if (sharpest >= kCrestDrop) return cruise;
    const float near = std::clamp((kCrestFar - crest) / (kCrestFar - kCrestNear), 0.0f, 1.0f);
    return (cruise - kCrestSpeed) * (1.0f - near) + kCrestSpeed;
}

}  // namespace nfsu
