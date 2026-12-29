#pragma once
// The driving aid of PostStep 0x4783c0, a torque on the body, checked against the original routine in an emulator
// (tests/test_assists). PostStep also calls 0x42a860, which never acts (docs/module-dynamics.md).
#include <array>

#include "core/math.h"

namespace nfsu {

struct FrontDriveFrame {
    std::array<Vec3, 3> axis;      // forward, left, up at the end of the last frame (car+0x90)
    Vec3 velocity;                 // car+0x70, same moment as axis
    float front_long[2] = {0, 0};  // front wheel force along the car, car frame, kN
    float cg_height = 0;           // phys+0x8
    float rear_drive_split = 0;
    int wheels_on_ground = 0;
};

// 0x479c30, front wheel drive only (not in drift), all wheels down, below 44.7 m/s and both front wheels driving:
// counter torque against the squat under acceleration.
Vec3 front_drive_torque(const FrontDriveFrame& f);

}  // namespace nfsu
