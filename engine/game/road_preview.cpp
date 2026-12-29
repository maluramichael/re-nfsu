#include "game/road_preview.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "game/road_walk.h"

namespace nfsu {
namespace {

constexpr float kPathSeconds = 2.0f;   // 0x6b5a14, look-ahead of the player's driver
constexpr float kPathMinimum = 50.0f;  // 0x700680, m
constexpr size_t kFewestNodes = 10;    // 0x5a59ae
constexpr size_t kMostNodes = 40;      // 0x5a59b8
constexpr float kSpread = 0.1f;        // 0x6b591c: the narrowed edges open by this much per metre
constexpr float kOuterSpread = 3.0f;   // 0x6b5920: times this in a curve
constexpr float kCurve = 0.12f;        // 0x6ccc9c, sine of the change of direction
constexpr float kNearEdge = 4.0f;      // 0x6b5924, m
constexpr float kWideRoad = 15.0f;     // 0x6b5928, m

float flat_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y;
}

float flat_length(Vec3 d) {
    return std::sqrt(flat_dot(d, d));
}

// The branches the player's driver follows by itself (0x59c820).
bool follows(size_t, const RoadLink& link) {
    const auto kind = BranchKind(link.racer_kind);
    return kind == BranchKind::Follow || kind == BranchKind::FollowPlayer;
}

RoadStep step_at(const RoadPlace& place, int side, const Route& route) {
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
    const int side = route.reverse() ? 1 : 0;
    // Our own choice of the first node. The original keeps the node from frame to frame.
    std::optional<RoadPlace> place = closest_road_place(roads, car.position, side, -1);
    if (!place->section) return {};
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
        place = next_road_place(roads, *place, side, follows);
        if (place) distance += flat_length(place->at().position - from);
    }
    narrow_edges(path, lines);
    return path;
}

}  // namespace nfsu
