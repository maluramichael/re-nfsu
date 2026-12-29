// Stability control and shift assist (engine/physics/vehicle_driver_options.cpp). That both change nothing while they
// are on is checked by race_same_everywhere, whose hashes are older than the options.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr const char* kCars[] = {"RX7", "GOLF", "SKYLINE"};  // rear, front and all wheel drive

CarInfo car(const std::string& game_dir, const char* name) {
    static const std::vector<CarInfo> all = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    return find_car_info(all, name);
}

std::string text(const char* what, float on, float off) {
    char line[160];
    std::snprintf(line, sizeof(line), "%s: on %.3f, off %.3f", what, double(on), double(off));
    return line;
}

void steps(Vehicle& v, const VehicleControls& c, int count) {
    for (int i = 0; i < count; ++i) v.step(c, kDt);
}

enum class Stability { On, Off };
enum class Handbrake { Free, Pulled };

// The car rolls at speed in a gear that fits, on level ground.
Vehicle rolling(const CarInfo& info, const GroundSource& ground, float speed, Stability stability) {
    Vehicle v(info, ground);
    v.set_human_driver(true);
    v.set_stability_control(stability == Stability::On);
    v.reset({0, 0, 0}, 0);
    constexpr bool kDriven = true;
    v.glide({0, 0, 0}, 0, speed, kDriven);
    return v;
}

// Largest slide angle in a bend at 35 m/s, with full throttle or with a short pull at the handbrake. The pull is
// looked at for one second: after that the car turns all the way round and the two settings tell nothing apart.
float slide_in_bend(Vehicle v, Handbrake lever) {
    const bool handbrake = lever == Handbrake::Pulled;
    VehicleControls c;
    c.steer = 1;
    c.throttle = handbrake ? 0.0f : 1.0f;
    float largest = 0;
    for (int i = 0; i < (handbrake ? 60 : 150); ++i) {
        c.handbrake = handbrake && i >= 20 && i < 40 ? 1.0f : 0.0f;
        v.step(c, kDt);
        largest = std::fmax(largest, std::fabs(v.slip_angle()));
    }
    return largest;
}

float speed_after_coasting(Vehicle v) {
    steps(v, {}, 120);
    return v.speed();
}

// Drag race car behind the start line, first gear, driver on the clutch himself.
Vehicle drag_car(const CarInfo& info, const GroundSource& ground, VehicleControls& c) {
    Vehicle v(info, ground);
    v.set_mode(DriveMode::Drag, 1);
    v.reset({0, 0, 0}, 0);
    c.automatic = false;
    c.shift_assist = false;
    c.throttle = 1;
    steps(v, c, 90);
    return v;
}

float pitch_degrees(const Vehicle& v) {
    return std::asin(v.forward().z) * 57.29578f;
}

// Lowest nose angle while the car backs up the slope of track 1005, steering to stay beside its middle.
float lowest_nose_on_slope(Vehicle& v, const TrackCollision& collision, float beside) {
    const Vec3 bottom = {-25, 46, 28.9f}, top = {-3, 99, 35.6f};
    const Vec3 dir = normalize({top.x - bottom.x, top.y - bottom.y, 0});
    const Vec3 start = bottom + Vec3{-dir.y, dir.x, 0} * beside;
    float z = start.z;
    collision.ground_height_at(start.x, start.y, z);
    v.reset({start.x, start.y, z}, std::atan2(-dir.y, -dir.x));
    float lowest = 0;
    for (int i = 0; i < 1800 && dot(v.position() - bottom, dir) < 55; ++i) {
        const float along = dot(v.position() - bottom, dir);
        const Vec3 to = bottom + Vec3{-dir.y, dir.x, 0} * beside + dir * (along + 8) - v.position();
        VehicleControls c;
        c.brake = v.speed() < 2.2f ? 1.0f : 0.0f;  // the key tapped, as a player does at walking pace
        c.steer = std::fmax(-1.0f, std::fmin(1.0f, dot(to, v.left()) / std::sqrt(to.x * to.x + to.y * to.y) * 3));
        v.step(c, kDt);
        lowest = std::fmin(lowest, pitch_degrees(v));
    }
    return lowest;
}

}  // namespace

// NFS-7200: the torque 0x42a860 never acts in the original, so an opponent's car turns like the player's.
NFSU_TEST_DATA(opponent_car_turns_like_the_players) {
    const Fpu24 fpu;
    const FlatGround ground;
    for (const char* name : kCars) {
        const CarInfo info = car(game_dir, name);
        const auto bend = [&](bool player) {
            Vehicle v(info, ground);
            v.set_human_driver(player);
            v.reset({0, 0, 0}, 0);
            VehicleControls c;
            c.throttle = 0.6f;
            for (int i = 0; i < 360; ++i) {
                c.steer = i < 120 ? 0.0f : 0.4f;
                v.step(c, kDt);
            }
            return v;
        };
        const Vehicle player = bend(true), opponent = bend(false);
        const Vec3 apart = player.position() - opponent.position();
        const float turned = std::fabs(player.heading());
        check(turned > 0.2f && dot(apart, apart) == 0 && player.heading() == opponent.heading(),
              std::string(name) + ": heading of the player " + std::to_string(player.heading()) + ", of the opponent " +
                  std::to_string(opponent.heading()));
    }
}

// NFS-7120: the torque 0x42a860, fed with the wheel angle, turned a car that backs up onto its nose.
NFSU_TEST_DATA(reversing_with_the_wheel_turned_keeps_the_car_down) {
    const Fpu24 fpu;
    const FlatGround flat;
    const TrackCollision slope = TrackCollision::load(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1005.lzc")));
    for (const bool player : {true, false}) {
        for (const char* name : kCars) {
            const std::string who = std::string(name) + (player ? ", player: " : ", opponent: ");
            Vehicle v(car(game_dir, name), flat);
            v.set_human_driver(player);
            v.reset({0, 0, 0}, 0);
            float lowest = 0;
            for (int i = 0; i < 600; ++i) {
                VehicleControls c;
                c.brake = 1;
                c.steer = i < 90 ? 0.0f : 0.5f;
                v.step(c, kDt);
                lowest = std::fmin(lowest, pitch_degrees(v));
            }
            check(lowest > -6, who + "flat ground, lowest nose " + std::to_string(lowest) + " degrees");
            Vehicle up(car(game_dir, name), slope);
            up.set_human_driver(player);
            const float nose = lowest_nose_on_slope(up, slope, 4);
            // The road itself points the nose down by up to 12 degrees.
            check(nose > -18, who + "slope of track 1005, lowest nose " + std::to_string(nose) + " degrees");
        }
    }
}

NFSU_TEST_DATA(stability_control_off_drives_freer) {
    const FlatGround ground;
    for (const char* name : kCars) {
        const CarInfo info = car(game_dir, name);
        const std::string who = std::string(name) + ", ";
        // Less help for the rear under power: the car slides further.
        const float slide_on = slide_in_bend(rolling(info, ground, 35, Stability::On), Handbrake::Free);
        const float slide_off = slide_in_bend(rolling(info, ground, 35, Stability::Off), Handbrake::Free);
        check(slide_off > 1.3f * slide_on, who + text("slide under power", slide_on, slide_off));
        // 0x477960: the handbrake only gets its extra bite once the car slides.
        const float pull_on = slide_in_bend(rolling(info, ground, 35, Stability::On), Handbrake::Pulled);
        const float pull_off = slide_in_bend(rolling(info, ground, 35, Stability::Off), Handbrake::Pulled);
        check(pull_off < 0.7f * pull_on, who + text("slide after the handbrake", pull_on, pull_off));
        // 0x46d19f: 40 % of the engine brake.
        const float coast_on = speed_after_coasting(rolling(info, ground, 30, Stability::On));
        const float coast_off = speed_after_coasting(rolling(info, ground, 30, Stability::Off));
        check(coast_off > coast_on + 0.2f && coast_off < 30, who + text("speed after coasting", coast_on, coast_off));
    }
}

NFSU_TEST_DATA(stability_control_of_the_player_only) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.opponent_cars = {"GOLF"};
    check(RaceSimulation(game_dir, setup).racer(0).vehicle->stability_control(), "on by default");
    setup.stability_control = false;
    RaceSimulation sim(game_dir, setup);
    check(!sim.racer(0).vehicle->stability_control() && sim.racer(1).vehicle->stability_control(),
          "off for the player, on for the opponent");
    sim.set_stability_control(true);
    check(sim.racer(0).vehicle->stability_control(), "and on again in the running race");
}

NFSU_TEST_DATA(shift_assist_off_needs_the_clutch) {
    const Fpu24 fpu;
    const FlatGround ground;
    for (const char* name : kCars) {
        const std::string who = std::string(name) + ": ";
        VehicleControls c;
        Vehicle v = drag_car(car(game_dir, name), ground, c);
        check(v.gear() == 1 && v.foot_clutch() && v.clutch() == 1 && v.speed() > 3, who + "moves off in first gear");

        // Without the clutch: the shift is missed and the throttle is off for 0.45 s (0x46e894, 0x46dec3).
        c.shift = 1;
        v.step(c, kDt);
        c.shift = 0;
        check(v.gear() == 1 && v.missed_shift(), who + "missed shift");
        steps(v, c, 5);
        check(v.gear() == 1 && v.engine_output() < 0, who + "no throttle after it");
        steps(v, c, 30);
        check(!v.missed_shift() && v.engine_output() > 0 && v.gear() == 1, who + "throttle back, still first gear");

        // With the clutch pressed the gear goes in and stays open until the pedal comes up.
        c.clutch = 1;
        v.step(c, kDt);
        check(v.clutch() == 0 && v.clutch_state() == 1, who + "clutch open");
        c.shift = 1;
        v.step(c, kDt);
        c.shift = 0;
        check(v.gear() == 2 && !v.missed_shift(), who + "second gear");
        steps(v, c, 10);
        check(v.clutch() == 0, who + "clutch stays open");
        c.clutch = 0.5f;
        v.step(c, kDt);
        check(v.clutch() == 0.5f && v.clutch_state() == 2, who + "half way up it slips");
        c.clutch = 0;
        const float before = v.speed();
        steps(v, c, 60);
        check(v.clutch() == 1 && v.clutch_state() == 3 && v.speed() > before, who + "closed, pulls on");
    }
}

NFSU_TEST_DATA(shift_assist_only_in_drag) {
    const FlatGround ground;
    const CarInfo info = car(game_dir, "RX7");
    // Other races keep the manual gearbox with its own clutch, drag does with the shift assist on.
    for (const bool drag : {false, true}) {
        Vehicle v(info, ground);
        if (drag) v.set_mode(DriveMode::Drag, 1);
        v.reset({0, 0, 0}, 0);
        VehicleControls c;
        c.automatic = false;
        c.shift_assist = drag;
        c.throttle = 1;
        for (int gear = v.gear(); gear < 2; ++gear) {
            c.shift = gear == 0 && drag ? 0 : 1;  // drag starts in first gear by itself
            v.step(c, kDt);
            c.shift = 0;
            steps(v, c, 60);
        }
        check(v.gear() == 2 && !v.foot_clutch() && !v.missed_shift(), drag ? "drag, assist on" : "street race");
    }
}
