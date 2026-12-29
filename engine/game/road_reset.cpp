#include "game/road_reset.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace nfsu {
namespace {

constexpr float kSameStretch = 100.0f;  // m along the route, own value: levels of a track are further apart
constexpr int kSideStreet = 1;          // RoadSection::list

struct Closest {
    const RoadNode* node = nullptr;
    float square = std::numeric_limits<float>::max();
};

}  // namespace

float reset_speed(const VehicleState& car, Vec3 route_tangent) {
    const float ahead = std::max(car.forward_speed(), 0.0f);
    const float along = std::max(car.forward.x * route_tangent.x + car.forward.y * route_tangent.y, 0.0f);
    return std::min(ahead * along, kMostResetSpeed);
}

const RoadNode* road_reset_node(const RoadNetwork& roads, const Route& route, const RoutePlace& car,
                                const std::function<bool(const RoadNode&)>& usable) {
    Closest same_stretch, anywhere;
    for (const RoadSection& section : roads.sections) {
        if (section.list == kSideStreet) continue;
        for (const RoadNode& node : section.nodes) {
            const float at = route.reverse() ? route.length() - node.route_distance : node.route_distance;
            const bool same = std::fabs(route.wrap_distance(at, car.distance)) <= kSameStretch;
            Closest& best = same ? same_stretch : anywhere;
            const Vec3 d = node.position - car.position;
            if (dot(d, d) < best.square && usable(node)) best = {&node, dot(d, d)};
        }
    }
    return same_stretch.node ? same_stretch.node : anywhere.node;
}

}  // namespace nfsu
