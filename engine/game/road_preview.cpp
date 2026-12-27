#include "game/road_preview.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace nfsu {
namespace {

constexpr float kPathSeconds = 2.0f;   // 0x6b5a14, look-ahead of the player's driver
constexpr float kPathMinimum = 50.0f;  // 0x700680, m
constexpr size_t kFewestNodes = 10;    // 0x5a59ae
constexpr size_t kMostNodes = 40;      // 0x5a59b8
constexpr float kSameNode = 0.1f;      // 0x6cc7b8, m: a branch to the place where the car is already
constexpr float kSpread = 0.1f;        // 0x6b591c: the narrowed edges open by this much per metre
constexpr float kOuterSpread = 3.0f;   // 0x6b5920: times this in a curve
constexpr float kCurve = 0.12f;        // 0x6ccc9c, sine of the change of direction
constexpr float kNearEdge = 4.0f;      // 0x6b5924, m
constexpr float kWideRoad = 15.0f;     // 0x6b5928, m
constexpr int kSideStreet = 1;         // RoadSection::list
constexpr uint8_t kNoLink = 0xff;      // RoadNode::link
constexpr uint8_t kFollow = 2;         // RoadLink::racer_kind the player's driver follows by itself (0x59c820)
constexpr uint8_t kFollowAlso = 8;     // the same
constexpr uint8_t kDeadEnd = 3;        // the list ends here (0x5a5426)

struct Place {
    const RoadSection* section = nullptr;
    int node = 0;

    const RoadNode& at() const { return section->nodes[size_t(node)]; }
};

float flat_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y;
}

float flat_length(Vec3 d) {
    return std::sqrt(flat_dot(d, d));
}

// Our own choice of the first node: the closest one of the race roads. The original keeps the node from frame to frame.
Place closest_node(const RoadNetwork& roads, Vec3 position) {
    Place best;
    float best_square = std::numeric_limits<float>::max();
    for (const RoadSection& s : roads.sections) {
        if (s.list == kSideStreet) continue;
        for (size_t i = 0; i < s.nodes.size(); ++i) {
            const Vec3 d = s.nodes[i].position - position;
            const float square = dot(d, d);
            if (square < best_square) best_square = square, best = {&s, int(i)};
        }
    }
    return best;
}

// Next node of the list (0x5a53c0): over a branch the driver takes, else the neighbour. nullopt: the list ends.
std::optional<Place> successor(const RoadNetwork& roads, const Place& from, int side) {
    for (const uint8_t index : from.at().link) {
        if (index == kNoLink) break;
        const RoadLink& link = roads.links[index];
        if (int(link.side) != side) continue;
        if (link.racer_kind == kDeadEnd) return std::nullopt;
        if (link.racer_kind == kFollow || link.racer_kind == kFollowAlso)
            return Place{roads.section(link.to_section), int(link.to_node)};
    }
    const int next = from.node + (side == 0 ? 1 : -1);
    if (next < 0 || next >= int(from.section->nodes.size())) return std::nullopt;
    return Place{from.section, next};
}

// Next node that is not where the car is already.
std::optional<Place> next_place(const RoadNetwork& roads, const Place& from, int side) {
    std::optional<Place> to = from;
    for (size_t guard = 0; guard < kMostNodes; ++guard) {
        to = successor(roads, *to, side);
        if (!to || flat_length(to->at().position - from.at().position) >= kSameNode) return to;
    }
    return std::nullopt;
}

RoadStep step_at(const Place& place, int side, const Route& route) {
    const RoadNode& n = place.at();
    RoadStep s;
    s.node = n.position;
    s.travel = n.travel(side);
    s.cross_slope = side == 0 ? n.cross_slope : -n.cross_slope;
    s.left = -(side == 0 ? n.width_left : n.width_right);
    s.right = side == 0 ? n.width_right : n.width_left;
    s.route_distance = side == 0 ? n.route_distance : route.length() - n.route_distance;
    return s;
}

// Sine of the change of direction from the first half of the list to the second, positive to the left (0x5a6860).
float bend(const std::vector<RoadStep>& path) {
    if (path.size() < 3) return 0;
    const size_t middle = path.size() / 2;
    const Vec3 a = path[middle].node - path.front().node, b = path.back().node - path[middle].node;
    const float lengths = flat_length(a) * flat_length(b);
    return lengths > 0 ? (a.x * b.y - a.y * b.x) / lengths : 0.0f;
}

// Racing lines at a node, m along across().
struct LineOffsets {
    float own = 0;      // of the car
    float fastest = 0;  // line 0
};

// 0x5a5c30, from the last node to the first. The edges count from the car's own racing line, but the line of sight
// (0x457300) adds the fastest line to them: that shift is in the original.
void narrow_edges(std::vector<RoadStep>& path, const std::vector<LineOffsets>& lines) {
    const float curve = bend(path);
    const bool to_left = curve >= kCurve, to_right = curve <= -kCurve;
    float left = 0, right = 0;
    for (size_t i = path.size(); i-- > 0;) {
        RoadStep& s = path[i];
        float own_left = s.left - lines[i].own, own_right = s.right - lines[i].own;
        if (i + 1 == path.size()) {
            left = own_left, right = own_right;
        } else {
            const float spread = kSpread * (path[i + 1].distance - s.distance);
            const bool wide = own_right - own_left >= kWideRoad;
            if (to_right && wide && own_left > -kNearEdge) own_left = 0;
            if (to_left && wide && own_right < kNearEdge) own_right = 0;
            left = std::max(own_left, left - (to_left ? kOuterSpread : 1.0f) * spread);
            right = std::min(own_right, right + (to_right ? kOuterSpread : 1.0f) * spread);
        }
        s.clear_left = left + lines[i].fastest;
        s.clear_right = right + lines[i].fastest;
    }
}

}  // namespace

Vec3 RoadStep::point(float lateral) const {
    const Vec3 a = across();
    return {node.x + a.x * lateral, node.y + a.y * lateral, node.z + cross_slope * lateral};
}

std::vector<RoadStep> road_preview(const RoadNetwork& roads, const Route& route, const RoadUser& car) {
    std::optional<Place> place = closest_node(roads, car.position);
    if (!place->section) return {};
    const int side = route.reverse() ? 1 : 0;
    const size_t fastest = size_t(side * kRacingLines),
                 own = fastest + size_t(std::clamp(car.line, 0, kRacingLines - 1));
    const float length = std::max(kPathSeconds * car.speed, kPathMinimum);
    std::vector<RoadStep> path;
    std::vector<LineOffsets> lines;
    float distance = 0, last = 0;
    size_t count = 0;  // with the nodes behind the car
    while (place && count < kMostNodes && (last <= length || count < kFewestNodes)) {
        RoadStep step = step_at(*place, side, route);
        step.distance = last = distance;
        const Vec3 from = step.node;
        ++count;
        // 0x5a6150: the list handed on starts in front of the car.
        if (!path.empty() || flat_dot(from - car.position, step.travel) > 0) {
            path.push_back(step);
            lines.push_back({place->at().line_offset[own], place->at().line_offset[fastest]});
        }
        place = next_place(roads, *place, side);
        if (place) distance += flat_length(place->at().position - from);
    }
    narrow_edges(path, lines);
    return path;
}

}  // namespace nfsu
