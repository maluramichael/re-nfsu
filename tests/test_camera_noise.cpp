// Camera noise of the drag race (scene/camera_noise) against values from Speed.exe 1.4 (0x483640, 0x47d780, 0x47d6c0).
#include <cmath>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "scene/camera_noise.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Angle between the lines of sight of two views, degrees. Exact to about 0.03 degrees.
float turned(const Mat4& a, const Mat4& b) {
    float cosine = 0;
    for (size_t i = 0; i < 3; ++i) cosine += a.m[i][2] * b.m[i][2];
    return std::acos(cosine < 1 ? cosine : 1.0f) * 57.29578f;
}

constexpr uint16_t kChaseFov = 0x32dc;

CameraMotion moving(float speed) {
    CameraMotion m;
    m.eye_velocity = {speed, 0, 0};
    m.fov = kChaseFov;
    return m;
}

CameraMotion with_nitrous(float speed) {
    CameraMotion m = moving(speed);
    m.nitrous = true;
    return m;
}

// Largest turn within ten seconds.
float largest_turn(CameraMotion motion) {
    const Mat4 view = Mat4::look_at({-6, 0, 2}, {0, 0, 1}, {0, 0, 1});
    float most = 0;
    for (int i = 0; i < 600; ++i) {
        motion.seconds = i / 60.0;
        most = std::fmax(most, turned(view, apply_camera_noise(view, motion)));
    }
    return most;
}

}  // namespace

NFSU_TEST(camera_noise_strength_by_speed) {
    check(camera_noise_strength(moving(10)) == 0 && std::fabs(camera_noise_strength(moving(25)) - 0.2f) < 1e-6f,
          "still up to 10 m/s, 0.2 at 25");
    check(std::fabs(camera_noise_strength(moving(55)) - 0.8f) < 1e-6f && camera_noise_strength(moving(200)) == 0.95f,
          "0.8 at 55, 0.95 from 100 on");
    check(std::fabs(camera_noise_strength(with_nitrous(55)) - 1.0f) < 1e-6f, "nitrous adds 0.2");
}

NFSU_TEST(camera_noise_waves) {
    // At 0 every octave reads the whole number 0: 1 - 1376312589 / 2^30, times 1 + 1/2 + ... + 1/32.
    check(std::fabs(fractal_noise(0) - (1.0f - 1376312589.0f / 1073741824.0f) * 1.96875f) < 1e-5f, "value at 0");
    float biggest = 0, jump = 0;
    for (int i = 0; i < 20000; ++i) {
        const float t = float(i) * 0.001f, a = fractal_noise(t);
        biggest = std::fmax(biggest, std::fabs(a));
        jump = std::fmax(jump, std::fabs(fractal_noise(t + 0.001f) - a));
    }
    check(biggest > 0.8f && biggest < 1.97f && jump < 0.1f, "between -2 and 2, without jumps");
}

NFSU_TEST(camera_noise_moves_the_picture) {
    const Mat4 view = Mat4::look_at({-6, 0, 2}, {0, 0, 1}, {0, 0, 1});
    CameraMotion slowly = moving(9), narrow = moving(70);
    slowly.seconds = 3.3;
    narrow.fov = kChaseFov / 4;
    const Mat4 slow = apply_camera_noise(view, slowly);
    check(turned(view, slow) < 0.05f, "nothing at 9 m/s");
    const float at_40 = largest_turn(moving(40)), at_70 = largest_turn(moving(70));
    check(at_40 > 0.2f && at_70 > 1.5f * at_40 && at_70 < 6.0f,
          "more with speed: " + std::to_string(at_40) + " and " + std::to_string(at_70) + " degrees");
    check(largest_turn(with_nitrous(70)) > at_70, "more with nitrous");
    check(largest_turn(narrow) < 0.35f * at_70, "less in a narrow picture");
}

NFSU_TEST_DATA(camera_noise_only_in_drag) {
    const CarInfo info =
        find_car_info(load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))), "RX7");
    ChaseCamera race(info), drag(info);
    drag.set_noise(true);
    float worst = 0, worst_race = 0;
    for (int i = 0; i < 240; ++i) {
        ChaseTarget car;
        car.velocity = {60, 0, 0};
        car.position = car.velocity * (float(i) / 60.0f);
        race.update(car, 1.0f / 60);
        drag.update(car, 1.0f / 60);
        worst = std::fmax(worst, turned(race.view(), drag.view()));
        worst_race = std::fmax(worst_race, turned(race.view(), race.mover().view().view));
    }
    check(worst_race < 0.05f, "a normal race stays still");
    check(worst > 0.3f && worst < 6.0f, "the drag camera trembles by up to " + std::to_string(worst) + " degrees");
}
