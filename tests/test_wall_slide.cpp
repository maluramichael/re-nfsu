// A car against a body that does not give way: friction 0.1 and the brake above 30 m/s (Speed.exe 1.4, 0x46c00c to
// 0x46c3d9, docs/module-dynamics.md).
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"

using namespace nfsu;
using namespace nfsu::test;

namespace {

CarInfo load_rx7(const std::string& game_dir) {
    return find_car_info(load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))), "RX7");
}

enum class Pose { Upright, OnItsSide };

struct Slide {
    float along = 0, away = 0;  // change of velocity against the motion along the wall and away from it, m/s
};

// The car drives along +x and 0.1 rad towards a wall on its left.
constexpr float kAngle = 0.1f;
constexpr float kHalfPi = 1.57079633f;

Slide slide(Vehicle& v, Vec3 arm, Vehicle::FixedBody wall) {
    const Vec3 before = v.velocity();
    v.resolve_contact({0, -1, 0}, 0.01f, &arm, wall);
    const Vec3 change = v.velocity() - before;
    return {-change.x, -change.y};
}

}  // namespace

NFSU_TEST_DATA(wall_slide_friction) {
    const FlatGround ground;
    const CarInfo rx7 = load_rx7(game_dir);
    const auto friction = [&](Pose pose, Vehicle::FixedBody wall) {
        Vehicle v(rx7, ground);
        v.glide({0, 0, 0}, kAngle, 20.0f);
        if (pose == Pose::OnItsSide) v.set_pose(v.center_of_mass(), {1, 0, 0}, {0, 0, 1});
        const Slide s = slide(v, {0, 0.9f, 0}, wall);
        return s.along / s.away;
    };
    const float wall = friction(Pose::Upright, Vehicle::upright_wall()), post = friction(Pose::Upright, {});
    const float tipped = friction(Pose::OnItsSide, Vehicle::upright_wall());
    check(std::fabs(wall - 0.1f) < 1e-3f, "upright car at a wall: friction " + std::to_string(wall));
    check(std::fabs(post - 0.1f) < 1e-3f, "upright car at a post: friction " + std::to_string(post));
    check(std::fabs(tipped - 0.3f) < 1e-3f, "car on its side at a wall: friction " + std::to_string(tipped));
}

NFSU_TEST_DATA(wall_slide_brake) {
    const FlatGround ground;
    const CarInfo rx7 = load_rx7(game_dir);
    // Impulse along the motion beyond the friction. The mass of an impulse is at least 1.85 t (0x6b727c).
    const auto brake = [&](float speed, Vehicle::FixedBody wall) {
        Vehicle v(rx7, ground);
        v.glide({0, 0, 0}, kAngle, speed);
        const Slide s = slide(v, {0, 0.9f, 0}, wall);
        return (s.along - 0.1f * s.away) * 1.85f;
    };
    // The wall pushes to the right (-y), the brake against a motion that points left has a part in the same direction.
    const float expected = 0.4f * (std::cos(kAngle) - 0.1f * std::sin(kAngle));
    const float slow = brake(29.0f, Vehicle::upright_wall()), fast = brake(31.0f, Vehicle::upright_wall());
    const float post = brake(31.0f, {});
    check(std::fabs(slow) < 2e-3f, "29 m/s: no brake, " + std::to_string(slow));
    check(std::fabs(fast - expected) < 2e-3f, "31 m/s at a wall: brake " + std::to_string(fast));
    check(std::fabs(post - expected) < 2e-3f, "31 m/s at a post: brake " + std::to_string(post));
}

NFSU_TEST_DATA(wall_slide_turns_less) {
    const FlatGround ground;
    const CarInfo rx7 = load_rx7(game_dir);
    const auto turned = [&](float speed) {
        Vehicle v(rx7, ground);
        v.glide({0, 0, 0}, kAngle, speed);
        slide(v, {1.5f, 0.9f, 0}, Vehicle::upright_wall());
        return std::fabs(v.yaw_rate());
    };
    const float slow = turned(29.0f), fast = turned(31.0f);
    check(slow > 0.1f && fast < 0.4f * slow,
          "turned by the wall: " + std::to_string(slow) + " rad/s at 29 m/s, " + std::to_string(fast) + " at 31 m/s");
}

// The oddity of the original: the inverse inertia is not turned with the car for the size of an impulse (0x46ba50).
// Reference: 0x46bae0 run in a CPU emulator with this car, 35.95 along x and 25.89 along y.
NFSU_TEST_DATA(contact_impulse_inertia_not_turned) {
    const FlatGround ground;
    const CarInfo rx7 = load_rx7(game_dir);
    const auto head_on = [&](float heading, Vec3 forward, Vehicle::FixedBody wall) {
        Vehicle v(rx7, ground);
        v.glide({0, 0, 0}, heading, 20.0f);
        const Vec3 arm = forward * 1.8f + Vec3{0, 0, 0.6f};
        return v.resolve_contact(forward * -1.0f, 0.01f, &arm, wall);
    };
    for (const Vehicle::FixedBody wall : {Vehicle::FixedBody{}, Vehicle::upright_wall()}) {
        const float x = head_on(0, {1, 0, 0}, wall), y = head_on(kHalfPi, {0, 1, 0}, wall);
        check(std::fabs(x / 35.951f - 1) < 0.02f && std::fabs(y / 25.886f - 1) < 0.02f,
              "impulse along x " + std::to_string(x) + ", along y " + std::to_string(y));
    }
}
