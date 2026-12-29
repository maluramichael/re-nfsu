// The simple physics of opponents and hit traffic (physics/vehicle_mellow.cpp) against the original, and the rules for
// when a car drives with it (game/mover_choice.h). The expected positions come from the original routines
// (Speed.exe 1.4, constructor 0x4740d0, frame 0x474a90), run in an emulator with the same car data and inputs.
#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/mover_choice.h"
#include "game/race_simulation.h"
#include "physics/body_force.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/rigid_body.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr bool kInGear = true;

struct Slope final : GroundSource {
    explicit Slope(float slope_rise) : rise(slope_rise) {}
    bool query(const Vec3& p, GroundHit& out) const override {
        out = GroundHit{};
        out.height = height + p.x * rise;
        out.normal = normalize({-rise, 0, 1});
        return true;
    }

    float rise;
    float height = 0;
};

struct Expected {
    int frame;
    float x, y;  // centre of gravity
    float speed, rpm;
    int gear;
};

struct Drive {
    const char* car;
    float speed;                                                // at the start
    float rise;                                                 // of the road
    std::function<void(int, VehicleControls&, float&)> inputs;  // frame, controls, rubber band
    std::vector<Expected> expected;
    int edge = -1;  // frame at which the road drops by 2.5 m
};

CarInfo car_info(const std::string& game_dir, const char* name) {
    return find_car_info(load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))), name);
}

void compare(const std::string& game_dir, const char* what, const Drive& d) {
    const Fpu24 fpu;
    Slope ground(d.rise);
    Vehicle v(car_info(game_dir, d.car), ground);
    if (d.speed > 0) v.glide({}, 0.3f, d.speed, kInGear);
    v.set_mover(Mover::Mellow);
    size_t next = 0;
    for (int frame = 0; next < d.expected.size(); ++frame) {
        VehicleControls c;
        float power = 1;
        d.inputs(frame, c, power);
        v.set_power_scale(power);
        if (frame == d.edge) ground.height = -2.5f;
        v.step(c, kDt);
        const Expected& e = d.expected[next];
        if (frame + 1 != e.frame) continue;
        const Vec3 cg = v.position() + v.forward() * v.info().cg_offset.x;
        const float away = std::hypot(cg.x - e.x, cg.y - e.y);
        check(away < 0.1f + 0.003f * std::hypot(e.x, e.y) && std::fabs(v.speed() - e.speed) < 0.1f &&
                  std::fabs(v.rpm() - e.rpm) < 20.0f && v.gear() == e.gear,
              std::string(what) + ", frame " + std::to_string(e.frame) + ": " + std::to_string(away) + " m away, " +
                  std::to_string(v.speed()) + " m/s, " + std::to_string(v.rpm()) + " rpm, gear " +
                  std::to_string(v.gear()));
        ++next;
    }
}

void full_throttle(int frame, VehicleControls& c, float&) {
    if (frame <= 700)
        c.throttle = 1;
    else
        c.brake = 1;
}

void brake_to_reverse(int frame, VehicleControls& c, float&) {
    if (frame < 400) c.brake = 1;
    if (frame > 600) c.throttle = 0.6f;
}

void corners(int frame, VehicleControls& c, float& power) {
    c.throttle = 1;
    if (frame >= 100 && frame < 300) c.steer = 0.35f;
    if (frame >= 300 && frame < 420) c.steer = -0.4f;
    if (frame >= 520 && frame < 560) c.steer = 0.2f;
    if (frame > 450) power = frame > 600 ? 0.8f : 1.3f;
}

}  // namespace

NFSU_TEST_DATA(mellow_mover_like_the_original) {
    compare(game_dir, "RX7 from a stand",
            {"RX7",
             0,
             0,
             full_throttle,
             {{60, 3.52f, 0, 6.99f, 5054, 1}, {300, 78.29f, 0, 27.17f, 7211, 2}, {720, 332.74f, 0, 29.91f, 850, 1}}});
    compare(game_dir, "Skyline from a stand",
            {"SKYLINE",
             0,
             0,
             full_throttle,
             {{60, 6.12f, 0, 12.86f, 6102, 1}, {300, 120.0f, 0, 39.76f, 7079, 3}, {720, 484.93f, 0, 39.02f, 5224, 1}}});
    compare(game_dir, "RX7 brakes uphill, then reverse",
            {"RX7",
             40,
             0.03f,
             brake_to_reverse,
             {{30, 13.90f, 4.31f, 17.19f, 850, 1},
              {120, 16.99f, 5.23f, 4.41f, 5162, -1},
              {600, -168.84f, -58.55f, 30.62f, 850, 1}}});
    compare(game_dir, "Civic in corners with rubber band",
            {"CIVIC",
             40,
             0,
             corners,
             {{120, 78.08f, 24.57f, 41.64f, 6602, 4},
              {300, 82.55f, 110.65f, 35.73f, 5680, 4},
              {600, 22.44f, 258.12f, 52.78f, 6168, 5}}});
    compare(
        game_dir, "RX7 in corners with rubber band",
        {"RX7", 40, 0, corners, {{240, 95.62f, 94.90f, 41.52f, 7361, 3}, {600, -40.98f, 246.88f, 73.19f, 7850, 5}}});
    compare(game_dir, "RX7 over an edge",
            {"RX7",
             30,
             0,
             full_throttle,
             {{40, 19.58f, 6.06f, 31.30f, 6384, 4}, {120, 65.48f, 20.21f, 37.90f, 6709, 3}},
             10});
}

NFSU_TEST_DATA(mover_switch_keeps_the_ride) {
    const FlatGround ground;
    Vehicle v(car_info(game_dir, "RX7"), ground);
    v.glide({}, 0, 30, kInGear);
    VehicleControls c;
    c.throttle = 1;
    for (int i = 0; i < 60; ++i) v.step(c, kDt);
    for (const Mover to : {Mover::Mellow, Mover::Full}) {
        const Vec3 position = v.position(), velocity = v.velocity();
        const float rpm = v.rpm();
        const int gear = v.gear();
        v.set_mover(to);
        check(v.mover() == to && rigid::length(v.position() - position) == 0.0f &&
                  rigid::length(v.velocity() - velocity) == 0.0f && v.gear() == gear &&
                  std::fabs(v.rpm() - rpm) < 0.05f * rpm,
              "place, speed, gear and engine speed stay the same");
        v.step(c, kDt);
        check(std::fabs(v.velocity().z) < 0.3f && std::fabs(v.speed() - rigid::length(velocity)) < 0.5f,
              "the next step goes on without a jerk: " + std::to_string(v.velocity().z) + " m/s upwards");
        for (int i = 0; i < 60; ++i) v.step(c, kDt);
    }
}

NFSU_TEST_DATA(mover_choice_time) {
    Slope ground(0);
    Vehicle v(car_info(game_dir, "RX7"), ground);
    v.glide({}, 0, 30, kInGear);
    const auto full_seconds = [&](MoverChoice& choice, const std::function<void(int)>& each) {
        int frames = 0;
        do {
            each(frames);
            choice.update(v, Mover::Mellow, kDt);
            v.step({}, kDt);
            ++frames;
        } while (v.mover() == Mover::Full && frames < 60 * 20);
        return float(frames) * kDt;
    };
    MoverChoice choice;
    choice.update(v, Mover::Mellow, kDt);
    check(v.mover() == Mover::Mellow, "an opponent drives with the simple physics");
    choice.full_for_a_while();
    const float plain = full_seconds(choice, [](int) {});
    check(std::fabs(plain - 5.0f) < 0.1f, "full physics after a hit for " + std::to_string(plain) + " s, wanted 5");
    choice.full_for_a_while();
    const float airborne = full_seconds(choice, [&](int frame) {
        if (frame == 290) ground.height = -2.5f;  // in the air when the time is over
    });
    check(std::fabs(airborne - 6.0f) < 0.1f, "in the air one second longer: " + std::to_string(airborne) + " s");
    choice.update(v, Mover::Full, kDt);
    check(v.mover() == Mover::Full, "a car that is out of the race drives with the full physics");
}

NFSU_TEST_DATA(mover_in_races) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"CIVIC"};
    RaceSimulation street(game_dir, setup);
    float quiet = 0;  // s since the start or the last time the two cars touched
    float first_mellow = 0, longest_full = 0;
    int contacts = 0;
    bool player_full = true;
    for (int i = 0; i < 60 * 30; ++i) {
        street.update(RaceSimulation::kStep);
        player_full = player_full && street.racer(0).vehicle->mover() == Mover::Full;
        const bool touched = street.car_contacts() != contacts;
        contacts = street.car_contacts();
        quiet = touched || street.race().state() == RaceState::Countdown ? 0 : quiet + RaceSimulation::kStep;
        if (street.racer(1).vehicle->mover() == Mover::Full)
            longest_full = std::max(longest_full, quiet);
        else if (first_mellow == 0)
            first_mellow = quiet;
    }
    check(player_full, "the player keeps the full physics");
    // One second more for each time it is in the air at the end.
    check(first_mellow > 4.9f && longest_full > 4.9f && longest_full < 8.0f,
          "the opponent has the full physics for up to " + std::to_string(longest_full) +
              " s after the start or a hit (" + std::to_string(contacts) + " contacts)");

    setup.track_id = 1201;
    setup.mode = DriveMode::Drag;
    RaceSimulation drag(game_dir, setup);
    bool all_full = true;
    for (int i = 0; i < 60 * 12; ++i) {
        drag.update(RaceSimulation::kStep);
        for (size_t k = 0; k < drag.racer_count(); ++k)
            all_full = all_full && drag.racer(k).vehicle->mover() == Mover::Full;
    }
    check(all_full, "everybody in a drag race keeps the full physics");
}
