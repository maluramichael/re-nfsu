#include "game/road_obstacle.h"

#include <cmath>

namespace nfsu {

RoadObstacle on_route(const RouteSample& s, const MovingBox& box) {
    const auto& [position, forward, velocity, size] = box;
    const Vec3 across = lateral_axis(s.tangent);
    const float along = std::fabs(forward.x * s.tangent.x + forward.y * s.tangent.y);
    const float sideways = std::fabs(forward.x * across.x + forward.y * across.y);
    const float hl = size.x * 0.5f, hw = size.y * 0.5f;
    RoadObstacle o;
    o.distance = s.distance;
    o.lateral = s.lateral;
    o.speed = velocity.x * s.tangent.x + velocity.y * s.tangent.y;
    o.lateral_speed = velocity.x * across.x + velocity.y * across.y;
    o.half_length = along * hl + sideways * hw;
    o.half_width = sideways * hl + along * hw;
    o.height = position.z;
    o.position = position;
    return o;
}

}  // namespace nfsu
