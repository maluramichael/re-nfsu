// Driving aids 0x42a860 and 0x479c30 against the original routines of Speed.exe 1.4, run in an emulator with the same
// inputs. Expected values are the torques in kN*m.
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

SteerAssistFrame frame(std::array<float, 3> angles, Vec3 velocity, Vec3 omega, float steer_deg) {
    SteerAssistFrame f;
    f.axis = axes(angles[0], angles[1], angles[2]);
    f.velocity = velocity;
    f.omega = omega;
    f.mass = 1.3f;
    // A short as in the game: 65536 = 360 degrees.
    f.steer = float(static_cast<short>(int(steer_deg * 65536.0f / 360.0f))) * (6.2831853f / 65536.0f);
    f.wheels_on_ground = 4;
    return f;
}

}  // namespace

NFSU_TEST(steer_assist_like_original) {
    expect("straight, 20 degrees left", steer_assist_torque(frame({0, 0, 0}, {15, 0, 0}, {}, 20)), {0, 0, -3.91809f});
    expect("angled and turning",
           steer_assist_torque(frame({0.3f, 0.02f, -0.03f}, {20, 3, 0.1f}, {0.1f, -0.2f, 0.9f}, -15)),
           {-0.87184f, 1.81312f, -7.30394f});
    SteerAssistFrame heavy = frame({1.2f, 0, 0}, {5, 14, 0}, {0, 0, 2.5f}, 8);
    heavy.mass = 1.45f;
    heavy.wheels_on_ground = 3;
    expect("fast spin", steer_assist_torque(heavy), {0, 0, -72.95279f});
    SteerAssistFrame back = frame({-2, 0, 0}, {-10, -20, 0}, {0.3f, 0.3f, 0.3f}, 30);
    back.mass = 1.2f;
    expect("sideways", steer_assist_torque(back), {-0.53827f, -0.53827f, -9.63967f});
    expect("above 30 m/s", steer_assist_torque(frame({0, 0, 0}, {31, 0, 0}, {0, 0, 1}, 10)), {});
    SteerAssistFrame two = frame({0, 0, 0}, {15, 0, 0}, {0, 0, 1}, 10);
    two.wheels_on_ground = 2;
    expect("two wheels", steer_assist_torque(two), {});
}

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
