// Driving aid 0x479c30 against the original routine of Speed.exe 1.4, run in an emulator with the same inputs.
// Expected values are the torques in kN*m.
#include <cmath>
#include <cstdio>
#include <string>

#include "check.h"
#include "physics/assists.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Axes from yaw, pitch and roll.
std::array<Vec3, 3> axes(float yaw, float pitch, float roll) {
    const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
    const float cr = std::cos(roll), sr = std::sin(roll);
    const Vec3 forward{cy * cp, sy * cp, sp};
    const Vec3 left{-sy * cr - cy * sp * sr, cy * cr - sy * sp * sr, cp * sr};
    return {forward, left, cross(forward, left)};
}

void expect(const char* name, Vec3 got, Vec3 want) {
    const Vec3 d = got - want;
    char line[160];
    std::snprintf(line, sizeof(line), "%s: (%.4f %.4f %.4f), original (%.4f %.4f %.4f)", name, double(got.x),
                  double(got.y), double(got.z), double(want.x), double(want.y), double(want.z));
    check(std::sqrt(dot(d, d)) < 0.02f, line);
}

}  // namespace

NFSU_TEST(front_drive_torque_like_original) {
    // Force along the car from wheel force and steering angle as in 0x587de0.
    const auto torque = [](std::array<float, 3> angles, Vec3 velocity, float fx0, float fx1) {
        FrontDriveFrame f;
        f.axis = axes(angles[0], angles[1], angles[2]);
        f.velocity = velocity;
        f.front_long[0] = fx0;
        f.front_long[1] = fx1;
        f.cg_height = 0.35f;
        f.wheels_on_ground = 4;
        return f;
    };
    const auto along = [](float fx, float fy, float steer) { return fx * std::cos(steer) - fy * std::sin(steer); };
    expect("straight", front_drive_torque(torque({0, 0, 0}, {15, 0, 0}, along(3, 1, 0.2f), along(2.5f, 1.5f, 0.25f))),
           {0, 2.93553f, 0});
    FrontDriveFrame turned = torque({0.7f, 0.05f, -0.04f}, {20, 15, 0}, along(2, -3, -0.3f), along(1, -2, -0.3f));
    turned.cg_height = 0.4f;
    expect("turned", front_drive_torque(turned), {-0.62532f, 0.74241f, 0});
    expect("one wheel braking", front_drive_torque(torque({0, 0, 0}, {15, 0, 0}, -1, 2)), {});
    expect("above 44.7 m/s", front_drive_torque(torque({0, 0, 0}, {45, 0, 0}, 3, 2)), {});
    FrontDriveFrame rear = torque({0, 0, 0}, {15, 0, 0}, 3, 2);
    rear.rear_drive_split = 1;
    expect("rear wheel drive", front_drive_torque(rear), {});
}
