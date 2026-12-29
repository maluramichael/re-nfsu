// A car against a body that does not give way: friction 0.1 (Speed.exe 1.4, 0x46c00c to 0x46c09b,
// docs/module-dynamics.md).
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
