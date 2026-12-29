// The race camera beside a wall: the push of the original (0x4838e0) keeps the eye away from it without a jump. Road,
// wall and drive are made up, so no change of the physics, the opponents or the walls of a track moves the numbers.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

#include "built_track.h"
#include "check.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kWallY = 8.0f;
constexpr float kRoadLength = 96.0f;

// A flat road along +x with a wall on its left, in panels of 16 m.
TrackCollision road_with_wall() {
    constexpr float kPanel = 16.0f, kWallHeight = 4.0f, kRight = -24.0f;
    std::vector<nfsu::test::BuiltFace> faces;
    for (int i = 0; i < static_cast<int>(kRoadLength / kPanel); ++i) {
        const float a = static_cast<float>(i) * kPanel, b = a + kPanel;
        faces.push_back({{Vec3{a, kRight, 0}, {b, kRight, 0}, {b, kWallY, 0}, {a, kWallY, 0}}});
        faces.push_back({{Vec3{a, kWallY, 0}, {b, kWallY, 0}, {b, kWallY, kWallHeight}, {a, kWallY, kWallHeight}},
                         collision_flag::Wall});
    }
    return nfsu::test::BuiltTrack(faces, {0, kRight, 0}, {kRoadLength, kWallY, kWallHeight}).collision();
}

// A car that squeezes along the wall and then steers away from it. Its tail, and with it the eye, swings to the wall.
class AlongTheWall {
public:
    ChaseTarget step() {
        constexpr float kSpeed = 8.5f, kStraight = 2.0f, kTurnRate = 0.8f, kLastHeading = 0.6f;  // m/s, s, rad/s, rad
        const float turning = static_cast<float>(++frame_) * kDt - kStraight;
        const float heading = -std::clamp(turning * kTurnRate, 0.0f, kLastHeading);
        ChaseTarget car;
        car.forward = {std::cos(heading), std::sin(heading), 0};
        car.left = {-car.forward.y, car.forward.x, 0};
        car.velocity = car.forward * kSpeed;
        car.speed = kSpeed;
        car.surface = 1;  // ROAD
        position_ = position_ + car.velocity * kDt;
        car.position = position_;
        return car;
    }

private:
    int frame_ = 0;
    Vec3 position_{16.0f, kWallY - 0.9f, 0};  // half a car's width beside the wall
};

CarInfo car_with_far_view() {
    CarInfo car;
    car.camera_rows[0].pov = kPovFar;
    car.camera_rows[0].distance = -5.8f;  // row 0 of the RX7
    car.camera_rows[0].height = 1.7f;
    return car;
}

float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

}  // namespace

NFSU_TEST(camera_wall_push_is_smooth) {
    constexpr float kWallGap = 0.7f;  // 0x6b6c88
    const TrackCollision track = road_with_wall();
    const CarInfo info = car_with_far_view();
    ChaseCamera camera(info), no_wall(info);
    camera.set_ground(&track);

    AlongTheWall drive;
    std::vector<Vec3> eyes;
    float gap = kWallY, gap_no_wall = kWallY, beside_push = 0;
    int pushed = 0;
    for (int i = 0; i < 300; ++i) {
        const ChaseTarget car = drive.step();
        camera.update(car, kDt);
        no_wall.update(car, kDt);
        eyes.push_back(camera.eye() - car.position);
        const Vec3 push = camera.eye() - no_wall.eye();
        gap = std::fmin(gap, kWallY - camera.eye().y);
        gap_no_wall = std::fmin(gap_no_wall, kWallY - no_wall.eye().y);
        beside_push = std::fmax(beside_push, std::hypot(push.x, push.z));
        if (push.y < -1e-4f) ++pushed;
    }
    float jerk = 0;
    for (size_t i = 2; i < eyes.size(); ++i) jerk = std::fmax(jerk, length(eyes[i] - eyes[i - 1] * 2.0f + eyes[i - 2]));
    std::printf("     gap %.4f m, without walls %.4f m, pushed in %d frames, jerk %.4f m\n", gap, gap_no_wall, pushed,
                jerk);

    check(gap_no_wall > 0 && gap_no_wall < kWallGap - 0.2f, "without the check the eye comes too near to the wall");
    check(std::fabs(gap - kWallGap) < 1e-3f, "the wall keeps the eye 0.7 m away (0x4838e0)");
    check(pushed > 20 && pushed < 200, "the wall pushes for a part of the drive only");
    check(beside_push < 1e-3f, "the push goes along the normal of the wall");
    // When the wall lets go, the eye goes from rest to 3 m/s sideways: 0.05 m per frame. A push that began or ended at
    // once would be a jump of 0.36 m.
    check(jerk < 0.1f, "the push begins and ends without a jump, also at the joints of the wall");
}
