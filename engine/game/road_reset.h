#pragma once
// Where a car goes that is put back on the road (Player__ResetToRoute 0x4314a0 of Speed.exe 1.4, branch with the road
// network): onto the node of the road network its driver follows (driver+0x3d8), in the middle of the road, at the
// height of the node (0x427f70, 0x4422b0). So it stays on its level where a track runs over itself.
//
// The original steps from node to node every frame. Here the node is looked up when it is needed: the closest one in
// space among those near the place on the route where the car is counted.
#include <functional>

#include "assets/road_network.h"
#include "core/math.h"
#include "game/route.h"
#include "game/vehicle_state.h"

namespace nfsu {

constexpr float kMostResetSpeed = 8.0f;  // m/s, 0x700d58

// Speed (m/s) at which a car rolls on after a reset (0x4314e7 to 0x431551, the same in 0x4265ad for the computer's cars
// and in drag races): its forward speed as far as it went along the route, between 0 and kMostResetSpeed.
// route_tangent: direction of the race at the car, flat, length 1.
float reset_speed(const VehicleState& car, Vec3 route_tangent);

// A car on the route: its position and its distance along the route (RouteSample::distance).
struct RoutePlace {
    Vec3 position;
    float distance = 0;
};

// nullptr without a usable node.
const RoadNode* road_reset_node(const RoadNetwork& roads, const Route& route, const RoutePlace& car,
                                const std::function<bool(const RoadNode&)>& usable);

}  // namespace nfsu
