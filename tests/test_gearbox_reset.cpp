// The gearbox after a reset (InitWheelParams 0x4782c0) and the starts that follow from it.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr int kCountdownFrames = 180;
constexpr int kMaxStartFrames = 900;
constexpr float kSixtyMph = 26.82f;   // m/s
constexpr int kClutchClosed = 3;      // DriveTrain+0x44
constexpr float kResetRpm = 1000.0f;  // car state +0x3a0, 0x464dad

std::vector<CarInfo> load_cars(const std::string& game_dir) {
    return load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
}

void stand_through_countdown(Vehicle& car, const VehicleControls& controls) {
    car.set_pre_race(true);
    car.set_start_line(true);
    for (int i = 0; i < kCountdownFrames; ++i) car.step(controls, kDt);
}

enum class Waiting { Handbrake, Revving };

struct Start {
    float to_gear = 0;   // s from GO until first gear is in
    float to_sixty = 0;  // s from GO to 60 mph
};

// A full throttle start from the grid. The computer's cars wait with the handbrake on, a player may rev.
Start start_from_grid(const CarInfo& info, Waiting waiting) {
    const FlatGround ground;
    Vehicle car(info, ground);
    VehicleControls hold;
    (waiting == Waiting::Revving ? hold.throttle : hold.handbrake) = 1;
    stand_through_countdown(car, hold);
    car.set_pre_race(false);
    car.set_start_line(false);
    VehicleControls go;
    go.throttle = 1;
    Start result;
    for (int i = 1; i <= kMaxStartFrames && result.to_sixty == 0; ++i) {
        car.step(go, kDt);
        const float t = static_cast<float>(i) * kDt;
        if (result.to_gear == 0 && car.gear() == 1) result.to_gear = t;
        if (car.forward_speed() >= kSixtyMph) result.to_sixty = t;
    }
    return result;
}

}  // namespace

NFSU_TEST_DATA(gearbox_after_reset) {
    const FlatGround ground;
    for (const CarInfo& info : load_cars(game_dir)) {
        if (info.transmission.gear_count < 1) continue;
        Vehicle car(info, ground);
        VehicleControls gas;
        gas.throttle = 1;
        for (int i = 0; i < 120; ++i) car.step(gas, kDt);
        car.reset({0, 0, 0}, 0);
        check(car.gear() == 0 && car.clutch_state() == kClutchClosed && car.clutch() == 1.0f,
              info.name + ": neutral with a closed clutch, state " + std::to_string(car.clutch_state()));
        check(std::fabs(car.rpm() - kResetRpm) < 1.0f,
              info.name + ": engine at " + std::to_string(car.rpm()) + " rpm after the reset");
    }
}

NFSU_TEST_DATA(gearbox_start_from_grid) {
    const std::vector<CarInfo> cars = load_cars(game_dir);
    for (const char* name : {"GOLF", "MIATA", "RX7", "SKYLINE", "RSX"}) {
        const CarInfo& info = find_car_info(cars, name);
        const Start waiting = start_from_grid(info, Waiting::Handbrake);
        const Start revving = start_from_grid(info, Waiting::Revving);
        std::printf("     %s: handbrake: gear %.3f s, 0-60 mph %.3f s; revving: gear %.3f s, 0-60 mph %.3f s\n", name,
                    double(waiting.to_gear), double(waiting.to_sixty), double(revving.to_gear),
                    double(revving.to_sixty));
        check(waiting.to_gear > 0 && waiting.to_sixty > 0, std::string(name) + ": drives off after the handbrake");
        check(revving.to_gear > 0 && revving.to_sixty > 0, std::string(name) + ": drives off after revving");
    }
}

// A reset in the race lets the car roll on at up to 8 m/s: it has to pull away from neutral.
NFSU_TEST_DATA(gearbox_rolling_reset) {
    constexpr float kRollSpeed = 8.0f;  // m/s, 0x427f24
    const FlatGround ground;
    const std::vector<CarInfo> cars = load_cars(game_dir);
    for (const char* name : {"GOLF", "MIATA", "RX7", "SKYLINE", "RSX"}) {
        Vehicle car(find_car_info(cars, name), ground);
        car.reset({0, 0, 0}, 0, kRollSpeed);
        VehicleControls go;
        go.throttle = 1;
        float to_gear = 0, after_one_second = 0;
        for (int i = 1; i <= 120; ++i) {
            car.step(go, kDt);
            if (to_gear == 0 && car.gear() == 1) to_gear = static_cast<float>(i) * kDt;
            if (i == 60) after_one_second = car.forward_speed();
        }
        std::printf("     %s: first gear after %.3f s, %.2f m/s after 1 s, %.2f m/s after 2 s\n", name, double(to_gear),
                    double(after_one_second), double(car.forward_speed()));
        check(to_gear > 0 && car.forward_speed() > kRollSpeed, std::string(name) + ": pulls away from neutral");
    }
}
