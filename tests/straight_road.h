#pragma once
// A flat, straight road along +x for the camera tests: a node every 10 m, 8 m to each edge.
#include <cmath>
#include <vector>

#include "game/road_preview.h"

namespace nfsu::test {

inline std::vector<RoadStep> straight_road(Vec3 position, float /*speed*/) {
    constexpr float kSpacing = 10.0f, kHalfWidth = 8.0f;
    std::vector<RoadStep> road;
    const float first = (std::floor(position.x / kSpacing) + 1) * kSpacing;
    for (int i = 0; i < 12; ++i) {
        RoadStep s;
        s.distance = float(i) * kSpacing;
        s.node = {first + s.distance, 0, 0};
        s.travel = {1, 0, 0};
        s.route_distance = s.node.x;
        s.left = s.clear_left = -kHalfWidth;
        s.right = s.clear_right = kHalfWidth;
        road.push_back(s);
    }
    return road;
}

}  // namespace nfsu::test
