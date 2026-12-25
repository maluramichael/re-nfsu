#include "physics/assists.h"

#include <cmath>

#include "core/sim_math.h"
#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

constexpr float kAssistMinSpeed = 1.0f;    // 0x6b7c08
constexpr float kAssistMaxSpeed = 30.0f;   // 0x6b7c0c
constexpr float kAssistMinUp = 0.1f;       // 0x6cc7b8
constexpr float kAlignStiffness = 50.0f;   // 0x6b7c04
constexpr float kFrontSplit = 0.2f;        // 0x6cc960
constexpr float kFrontMaxSpeed = 44.7f;    // 0x6b7138
constexpr float kFrontPitchGain = -1.75f;  // 0x6b7140

}  // namespace

Vec3 steer_assist_torque(const SteerAssistFrame& f) {
    const float speed = std::sqrt(dot(f.velocity, f.velocity));
    if (speed < kAssistMinSpeed || speed > kAssistMaxSpeed || f.axis[2].z < kAssistMinUp || f.wheels_on_ground < 3 ||
        f.steer == 0)
        return {};
    // Damping after table 0x706490 (same points as for spinning in the air, 0x4791f0).
    Vec3 torque = f.omega * (-dyn::kAirSpin(std::sqrt(dot(f.omega, f.omega))) * f.mass);
    // Wheel direction in the world against the direction of travel in the plane.
    const Vec3 wheels = f.axis[0] * sim::cos(f.steer) + f.axis[1] * sim::sin(f.steer);
    Vec3 heading{f.velocity.x, f.velocity.y, 0};
    const float flat = std::sqrt(dot(heading, heading));
    if (flat == 0) return torque;
    heading = heading * (1.0f / flat);
    const Vec3 axis = cross(heading, wheels);
    const float length = std::sqrt(dot(axis, axis));
    if (length > 0) torque = torque + axis * ((dot(wheels, heading) - 1.0f) * f.mass * kAlignStiffness / length);
    return torque;
}

Vec3 front_drive_torque(const FrontDriveFrame& f) {
    if (f.rear_drive_split >= kFrontSplit || f.wheels_on_ground != 4 ||
        std::sqrt(dot(f.velocity, f.velocity)) >= kFrontMaxSpeed || !(f.front_long[0] > 0) || !(f.front_long[1] > 0))
        return {};
    const Vec3 force = f.axis[0] * (f.front_long[0] + f.front_long[1]);
    return cross(Vec3{0, 0, -f.cg_height}, force) * kFrontPitchGain;
}

}  // namespace nfsu
