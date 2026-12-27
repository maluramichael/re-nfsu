#pragma once
// Where the jump camera stands and what it sees (Speed.exe 1.4: road in front of the car 0x42c4b0, places 0x42c6d0
// cases 0xf and 0x10, picture TrackCarCameraMover 0x485c00).
#include <cstdint>
#include <optional>
#include <vector>

#include "game/road_preview.h"
#include "scene/camera_target.h"
#include "scene/camera_view.h"

namespace nfsu {

class GroundSource;

enum class JumpPicture { TakeOff, Landing };

struct JumpShot {
    Vec3 takeoff;          // eye at the take-off, on one edge of the road about 60 m ahead
    Vec3 landing;          // eye at the landing, on the other edge two nodes ahead
    float side = 0;        // share of half the picture by which the car stands beside the middle, + to the right
    float route_from = 0;  // route distance of the car when the picture starts (ChaseTarget::route_distance)
    float route_to = 0;    // route distance of the node of the take-off eye
};

// Places on track where the original starts no jump camera (0x42c4b0).
bool jump_camera_blocked(int track_id, Vec3 position);

// nullopt: the road ahead is too short, then no jump or crash camera starts.
std::optional<JumpShot> find_jump_shot(const std::vector<RoadStep>& road, const ChaseTarget& car,
                                       const GroundSource* ground);

// Changes over to the landing picture.
void start_landing(JumpShot& shot, const ChaseTarget& car, const GroundSource* ground);

// The picture of the car from eye, which stands still.
CameraView jump_view(const JumpShot& shot, JumpPicture picture, const ChaseTarget& car);

}  // namespace nfsu
