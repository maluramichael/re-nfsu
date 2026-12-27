#pragma once
// The road ahead of a car: the nodes of the road network it will pass, with the edges of the road (Speed.exe 1.4: list
// of the driver of the car, built in 0x5a58d0 with the successor 0x5a53c0, edges narrowed in 0x5a5c30).
// Left out: at a branch the original moves its racing line over to the new one within a few metres (0.04 per metre).
#include <vector>

#include "assets/road_network.h"
#include "core/math.h"
#include "game/route.h"

namespace nfsu {

struct RoadStep {
    Vec3 node;
    Vec3 travel;               // direction of the race here
    float cross_slope = 0;     // rise per metre along across()
    float distance = 0;        // along the path from its first node, m
    float route_distance = 0;  // on the race route in race direction, m (RouteSample::distance)
    // Edges of the road, m along across(): left is negative.
    float left = 0, right = 0;
    // The same edges narrowed so that a car can follow them (0x5a5c30): line of sight and driving line stay between.
    float clear_left = 0, clear_right = 0;

    Vec3 across() const { return lateral_axis(travel); }
    Vec3 point(float lateral) const;  // 0x4422b0, 0x442330
};

// The car whose way is looked up.
struct RoadUser {
    int line = 0;  // racing line (performance class)
    Vec3 position;
    float speed = 0;  // m/s, decides how far the list goes
};

// The road from the first node in front of the car. Empty without a road network.
std::vector<RoadStep> road_preview(const RoadNetwork& roads, const Route& route, const RoadUser& car);

}  // namespace nfsu
