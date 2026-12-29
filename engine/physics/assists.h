#pragma once
// Two driving aids of PostStep 0x4783c0, both a torque on the body, checked against the original routines in an
// emulator (tests/test_assists).
#include <array>

#include "core/math.h"

namespace nfsu {

struct SteerAssistFrame {
    Vec3 omega;                // body rotation in the current substep
    std::array<Vec3, 3> axis;  // forward, left, up at the end of the last frame (car+0x90)
    Vec3 velocity;             // car+0x70, same moment as axis
    float mass = 0;
    float steer = 0;  // steering angle in rad, positive = left
    int wheels_on_ground = 0;
};

// 0x42a860, at 1 to 30 m/s with at least three wheels on the ground and an angle from the driver: damps rotation
// above 0.4 rad/s and turns the car so that the direction at that angle points where it travels. Who gets it:
// Vehicle::steer_assist.
Vec3 steer_assist_torque(const SteerAssistFrame& f);

struct FrontDriveFrame {
    std::array<Vec3, 3> axis;  // as in SteerAssistFrame
    Vec3 velocity;
    float front_long[2] = {0, 0};  // front wheel force along the car, car frame, kN
    float cg_height = 0;           // phys+0x8
    float rear_drive_split = 0;
    int wheels_on_ground = 0;
};

// 0x479c30, front wheel drive only (not in drift), all wheels down, below 44.7 m/s and both front wheels driving:
// counter torque against the squat under acceleration.
Vec3 front_drive_torque(const FrontDriveFrame& f);

}  // namespace nfsu
