// GetUnstuck of the opponents (game/opponent_unstuck.h) against the rules of Speed.exe 1.4 (0x451b00, 0x4519f0,
// 0x451dc0, 0x451f10, 0x452070), docs/module-dynamics/opponents.md "Actions of the opponents".
#include <cmath>
#include <string>

#include "check.h"
#include "fpu24.h"
#include "game/ai_driver.h"
#include "game/drive_direction.h"
#include "game/race_simulation.h"
#include "game/touch_timer.h"
#include "opponent_scene.h"

using namespace nfsu;
using namespace nfsu::test;

namespace {

// Stands with its nose at a wall, across the way.
Scene at_wall() {
    Scene s;
    s.own.speed = s.own.forward_speed = 0;
    s.own.front_touch = 0.41f;
    s.own.facing.line = 0.5f;
    return s;
}

// Drives at the speed, off the road in 0.5 s, and the point it steers at is on its side.
Scene leaving(float speed) {
    Scene s;
    s.own.speed = s.own.forward_speed = speed;
    s.own.lateral = 6;
    s.own.side_speed = 4;
    s.own.facing.target = 0.4f;
    return s;
}

bool starts(Scene s) {
    return s.after_step() == OpponentAction::GetUnstuck;
}

// Seconds until the action is over, at most 10.
double lasts(Scene& s) {
    double seconds = 0;
    while (s.after_step() == OpponentAction::GetUnstuck && seconds < 10) seconds += kStep, s.seconds += kStep;
    return seconds;
}

bool about(double a, double b) {
    return std::fabs(a - b) < 0.03;
}

}  // namespace

NFSU_TEST(opponent_unstuck_starts_at_a_wall) {
    check(starts(at_wall()), "0.4 s against something in front");
    Scene s = at_wall();
    s.own.front_touch = 0.39f;
    check(!starts(s), "not earlier");
    s = at_wall();
    s.own.forward_speed = s.own.speed = 5.1f;
    check(!starts(s), "not above 5 m/s");
    s = at_wall();
    s.own.front_touch = 0, s.own.rear_touch = 2;
    check(!starts(s), "not for something behind it");
    s = at_wall();
    s.seconds = 12;
    check(!starts(s), "not in the opening");
    s = at_wall();
    s.own.wheels_on_ground = 0, s.own.upright = 0;
    s.own.front_touch = 0;
    check(s.after_step() == OpponentAction::Accident, "on its side");
    s.own.front_touch = 1;
    check(s.after_step() == OpponentAction::GetUnstuck, "takes the place of Accident");
}

NFSU_TEST(opponent_unstuck_starts_beside_the_road) {
    Scene s;
    s.own.outside = 19.9f;
    check(!starts(s), "less than 20 m beside the road");
    s.own.outside = 20;
    check(starts(s), "20 m beside the road");

    check(starts(leaving(25)), "leaves the road, the way is on its side");
    check(!starts(leaving(25.1f)), "not above 25 m/s");
    s = leaving(20);
    s.own.facing.target = 0.51f;
    check(!starts(s), "not when it drives towards its way");
    s = leaving(20);
    s.own.side_speed = 1.9f;
    check(!starts(s), "not when the edge is more than a second away");

    s = leaving(0.5f);
    s.own.side_speed = 0;
    s.own.facing.across = 0.2f;
    check(!starts(s), "hardly moves, the nose points along the road");
    s.own.facing.across = 0.6f;
    check(starts(s), "hardly moves, the nose points off the road");
    s.own.forward_speed = 0;
    check(!starts(s), "stands without touching anything");
}

NFSU_TEST(opponent_unstuck_ends) {
    Scene s = at_wall();
    check(about(lasts(s), 5), "after 5 s at the latest");
    check(s.after_step() == OpponentAction::Drive, "not again right after");
    s.seconds = kLate + 6.1;
    check(s.after_step() == OpponentAction::GetUnstuck, "but 6 s after the last start");

    s = at_wall();
    s.step();
    s.own.front_touch = 0, s.own.facing.line = 0.91f;
    check(about(lasts(s), 1.3), "free, but not before 1.3 s");
    s = at_wall();
    s.step();
    s.own.facing.line = 1;
    check(about(lasts(s), 5), "goes on while the wall is still there");
    s = at_wall();
    s.step();
    s.own.front_touch = 0, s.own.rear_touch = 0.5f;
    check(about(lasts(s), 1.3), "something behind it");
    s = at_wall();
    s.step();
    s.own.front_touch = 0, s.own.lateral = 7.5f, s.own.side_speed = 1, s.own.forward_speed = -5;
    check(about(lasts(s), 5), "towards the edge, but along the road");
    s = at_wall();
    s.step();
    s.own.front_touch = 0, s.own.lateral = 7.5f, s.own.side_speed = 1, s.own.forward_speed = -5;
    s.own.facing.road = 0.3f;
    check(about(lasts(s), 1.3), "across the road and off it backwards");
}

NFSU_TEST(opponent_unstuck_longer_after_a_rest) {
    const auto reverses = [](float outside, float along) {
        Scene s;
        s.own.speed = s.own.forward_speed = 0;
        s.own.outside = outside;
        s.own.along = along;
        for (int i = 0; i < 60 * 7; ++i) s.step(), s.seconds += kStep;
        s.own.front_touch = 1;
        s.step();
        s.own.front_touch = 0;
        return lasts(s);
    };
    check(about(reverses(2, 0.1f), 1.6), "1.6 s when it stood beside the road");
    check(about(reverses(-2, 0.1f), 1.3), "1.3 s when it stood on the road");
    check(about(reverses(2, 0.3f), 1.3), "1.3 s when it moved");
}

NFSU_TEST(opponent_unstuck_order) {
    Scene s = at_wall();
    s.others = {car_at(2, 0, 0)};
    s.others[0].touches = true;
    const OpponentActions::Order order = s.step();
    check(s.actions.action() == OpponentAction::GetUnstuck, "ranks above a hit");
    check(order.speed == -15.0f && order.offsets.empty() && !order.nitrous, "backwards with 15 m/s");
}

NFSU_TEST(drive_direction_changes) {
    DriveDirection d;
    DriveDirection::Phase p = d.update(-15, 6);
    check(!p.brake && p.reverse_gear && p.mirror_steering, "slow enough for the reverse gear at once");
    p = d.update(-15, 8);
    check(p.brake && !p.reverse_gear && !p.mirror_steering, "too fast forwards: brakes and still steers forwards");
    check(d.update(-15, 2.1f).brake, "until 2 m/s");
    check(d.update(-15, 1.9f).reverse_gear, "then backwards");
    check(!d.update(20, -6).brake, "slowly backwards: throttle");
    p = d.update(20, -8);
    check(p.brake && p.mirror_steering, "fast backwards: brakes and still steers backwards");
    p = d.update(20, -1.9f);
    check(!p.brake && !p.reverse_gear && !p.mirror_steering, "and drives on");
}

NFSU_TEST(touch_timer_gap) {
    constexpr bool kTouched = true;
    TouchTimer t;
    check(t.seconds() == 0, "nothing");
    t.update(kTouched, 0.1);
    for (int i = 0; i < 2; ++i) t.update(!kTouched, 0.1);
    t.update(kTouched, 0.1);
    check(same(static_cast<float>(t.seconds()), 0.3f), "a gap of 0.2 s does not end it");
    for (int i = 0; i < 4; ++i) t.update(!kTouched, 0.1);
    check(t.seconds() == 0, "0.4 s do");
    t.update(kTouched, 0.1);
    check(t.seconds() == 0, "the next touch starts anew");
}

// An opponent on 1001 is turned across the road and has to get back on its way.
NFSU_TEST_DATA(opponent_unstuck_in_a_race) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"GOLF"};
    RaceSimulation sim(game_dir, setup);
    while (sim.race().race_time() < 20) sim.update(RaceSimulation::kStep);
    const VehicleState before = sim.state_of(1);
    sim.racer(1).vehicle->reset(before.position, before.heading() + 1.5707963f, 15.0f);
    float slowest = 0;
    float to_the_point = 0;  // steering towards the point ahead while it rolls backwards, summed up
    int resets = 0;
    bool acted = false, forward_gear = false;
    for (int i = 0; i < 60 * 15; ++i) {
        sim.update(RaceSimulation::kStep);
        const SimRacer& r = sim.racer(1);
        const bool backs = r.ai->action() == OpponentAction::GetUnstuck;
        acted = acted || backs;
        forward_gear = forward_gear || (backs && r.vehicle->forward_speed() < 0 && r.vehicle->gear() > 0);
        slowest = std::min(slowest, r.vehicle->forward_speed());
        if (backs && r.vehicle->forward_speed() < 0) {
            const VehicleState car = sim.state_of(1);
            const float side = dot(lateral_axis(car.forward), r.ai->target_point() - car.position);
            to_the_point += r.last_controls.steer * (side > 0 ? -1.0f : 1.0f);  // the wheels turn left with +
        }
        for (const RaceEvent& e : sim.take_events()) resets += e.type == RaceEventType::Reset && e.racer == 1;
    }
    check(acted && !forward_gear && slowest < -0.5f, "backs out (" + std::to_string(slowest) + " m/s)");
    check(to_the_point < 0, "the wheels turn away from the point ahead (" + std::to_string(to_the_point) + ")");
    check(resets == 0, "without a reset");
    const VehicleState after = sim.state_of(1);
    const Vec3 way = after.position - before.position;
    check(after.forward_speed() > 10 && dot(way, way) > 50 * 50, "and drives on");
}
