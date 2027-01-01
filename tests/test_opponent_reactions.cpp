// JustGotHit, AvoidCross and Accident of the opponents (game/opponent_reactions.h) against the rules of Speed.exe 1.4
// (0x44ed70, 0x4522a0, 0x452b40, 0x452d20, 0x452630, 0x452710), docs/module-dynamics/opponents.md "Actions of the
// opponents".
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "fpu24.h"
#include "game/ai_driver.h"
#include "game/opponent_reactions.h"
#include "game/race_simulation.h"
#include "opponent_scene.h"

using namespace nfsu;
using namespace nfsu::test;

namespace {

Neighbour touching(float gap, float speed, float lateral) {
    Neighbour n = car_at(gap, speed, lateral);
    n.touches = true;
    return n;
}

// Comes out of a side street on the right, 40 m ahead, and is on the line in 1.1 s.
Neighbour crossing_car() {
    Neighbour n = car_at(40, 0, 8);
    n.traffic = true;
    n.side_speed = -7;
    n.side_street_end = 46.0f;
    return n;
}

void narrow_road(Scene& s) {
    for (PathNode& n : s.nodes) n.left = -1.5f, n.right = 1.5f;
}

std::optional<float> after_hit(const Scene& s, const Neighbour& hitter) {
    return speed_after_hit({s.seconds, kStep, s.own, s.others, s.nodes}, hitter);
}

CrossingSpeed at_crossing(const Scene& s, const Neighbour& crossing, int meet_step) {
    return speed_at_crossing({s.seconds, kStep, s.own, s.others, s.nodes}, crossing, meet_step);
}

}  // namespace

NFSU_TEST(opponent_hit_starts_and_ends) {
    Scene s;
    s.others = {touching(2, 30, 2)};
    check(s.after_step() == OpponentAction::JustGotHit, "a racer touches it");
    s.others[0].touches = false;
    check(s.after_step() != OpponentAction::JustGotHit, "over in the first frame without a contact");

    s = Scene();
    s.actions = OpponentActions({1, 0.0f});
    s.others = {touching(2, 30, 2)};
    check(s.after_step() == OpponentAction::JustGotHit, "nobody overlooks a hit");

    s = Scene();
    s.others = {car_at(18, 20, 0)};
    check(s.after_step() == OpponentAction::Avoid, "it avoids");
    s.others.push_back(touching(-2, 30, 2));
    s.others[1].id = 2;
    check(s.after_step() == OpponentAction::JustGotHit, "a hit ranks above Avoid");

    for (const int aggression : {1, 2}) {
        s = Scene(aggression);
        s.others = {car_at(-15, 42, 3)};
        s.step();
        s.others.push_back(touching(2, 30, 2));
        s.others[1].id = 2;
        check((s.after_step() == OpponentAction::Block) == (aggression == 2),
              "class " + std::to_string(aggression) + ": only class 2 keeps blocking");
    }
}

NFSU_TEST(opponent_hit_by_several) {
    Scene s;
    const auto hitter = [&] {
        const Neighbour* n = find_hitter({s.seconds, kStep, s.own, s.others, s.nodes});
        return n ? n->id : 0;
    };
    s.others = {car_at(2, 30, 2)};
    check(hitter() == 0, "beside it without a contact");
    s.others = {touching(-3, 30, 2), touching(2, 30, -2), touching(4, 30, 0)};
    for (size_t i = 0; i < 3; ++i) s.others[i].id = i + 1;
    check(hitter() == 2, "the closer one of two ahead before one behind");
    s.others[2].human = true;
    check(hitter() == 3, "the player before all others");
}

NFSU_TEST(opponent_hit_side_and_speed) {
    Scene s;
    s.others = {touching(1, 30, 2)};
    const std::vector<float> left = s.step().offsets;
    check(!left.empty() && *std::min_element(left.begin(), left.end()) < -1, "away from the car on the right");
    s = Scene();
    s.others = {touching(1, 30, -2)};
    const std::vector<float> right = s.step().offsets;
    check(!right.empty() && *std::max_element(right.begin(), right.end()) > 1, "away from the car on the left");

    s = Scene();
    check(same(after_hit(s, touching(3, 28, 2)).value_or(0), 27.9f), "0.1 m/s slower than an opponent ahead");
    check(after_hit(s, touching(-1, 28, 2)) == kFlatOut, "away from one behind");
    check(same(after_hit(s, touching(3, 12, 2)).value_or(0), 20), "never below 20 m/s");
    Neighbour player = touching(3, 28, 2);
    player.human = true;
    check(same(after_hit(s, player).value_or(0), 22), "6 m/s slower than the player ahead");
    player.gap = 1.7f;
    check(!after_hit(s, player), "side by side with the player: the speed of the road");
    player.gap = -3;
    check(after_hit(s, player) == kFlatOut, "away from the player behind");
}

NFSU_TEST(opponent_hit_towards_the_edge) {
    Scene s;
    s.own.braking = 12;
    s.own.lateral = 6;
    s.own.side_speed = 3;
    check(same(after_hit(s, touching(3, 40, 4)).value_or(0), 30 - 2.4f),
          "off the road in 0.7 s: 0.2 s of full braking");
    check(after_hit(s, touching(-3, 40, 4)) == kFlatOut, "but not when the other one is behind");
    s.own.side_speed = 1.5f;
    check(same(after_hit(s, touching(3, 40, 4)).value_or(0), 39.9f), "1.3 s are enough");
    s.own.lateral = 8.5f;
    check(same(after_hit(s, touching(3, 40, 4)).value_or(0), 30 - 2.4f), "beside the road and still going out");
    s.own.side_speed = -1.5f;
    check(same(after_hit(s, touching(3, 40, 4)).value_or(0), 39.9f), "beside the road on the way back");
}

NFSU_TEST(opponent_cross_starts_and_ends) {
    Scene s;
    s.others = {crossing_car()};
    s.others[0].side_street_end.reset();
    check(s.after_step() == OpponentAction::Avoid, "traffic of the race road is a matter of Avoid");
    s = Scene();
    s.actions = OpponentActions({1, 0.0f});
    s.others = {crossing_car()};
    check(s.after_step() == OpponentAction::AvoidCross, "traffic out of a side street, nobody overlooks it");
    s = Scene();
    s.others = {crossing_car()};
    s.others[0].gap = 70;
    check(s.after_step() == OpponentAction::Drive, "not before the last 2 s");

    // 46 m to the far edge and 2.3 m of its own length at 30 m/s.
    s = Scene();
    s.others = {crossing_car()};
    s.step();
    s.others.clear();
    s.step(1.5f);
    check(s.actions.action() == OpponentAction::AvoidCross, "the car is gone, the side street still ahead");
    s.step(0.1f);
    check(s.actions.action() == OpponentAction::AvoidCross, "it is not past with its tail");
    s.step(0.05f);
    check(s.actions.action() == OpponentAction::Drive, "past the side street it is over");
}

NFSU_TEST(opponent_cross_way) {
    Scene s;
    s.others = {crossing_car()};
    s.step();
    OpponentActions::Order order = s.step();
    check(!order.offsets.empty() && same(*std::max_element(order.offsets.begin(), order.offsets.end()), 4),
          "4 m to the right, behind the car from the right");
    check(order.speed == kFlatOut && !order.nitrous, "a clear way: no slower");
    s = Scene();
    s.others = {crossing_car()};
    s.others[0].place.lateral = -8;
    s.others[0].side_speed = 7;
    s.step();
    order = s.step();
    check(!order.offsets.empty() && same(*std::min_element(order.offsets.begin(), order.offsets.end()), -4),
          "4 m to the left, behind the car from the left");

    s = Scene();
    narrow_road(s);
    s.others = {crossing_car()};
    order = s.step();
    check(order.speed && *order.speed < 30 && *order.speed >= 20, "no way round: slower");
}

NFSU_TEST(opponent_cross_speed) {
    Scene s;
    const Neighbour distant = crossing_car();
    check(same(at_crossing(s, distant, 5).speed, 20.25f), "0.5 s: 0.675 of its speed");
    check(same(at_crossing(s, distant, 10).speed, 30 * 0.92475f), "1 s: in between");
    check(same(at_crossing(s, distant, 3).speed, 20), "never below 20 m/s");
    Neighbour close = crossing_car();
    close.gap = 30;
    const CrossingSpeed through = at_crossing(s, close, 10);
    check(through.speed == kFlatOut && through.nitrous, "it gets there first: flat out with nitrous");
    s.own.accel = 8;
    check(!at_crossing(s, close, 10).nitrous, "the own acceleration counts against it, as in the original");
    close.gap = -1;
    check(at_crossing(s, close, 0).speed == kFlatOut && !at_crossing(s, close, 0).nitrous, "already past it");
}

NFSU_TEST(opponent_accident) {
    Scene s;
    s.own.wheels_on_ground = 2;
    s.own.upright = 0.5f;
    check(s.after_step() == OpponentAction::Drive, "on two wheels it drives on");
    s.own.wheels_on_ground = 1;
    s.own.upright = 0.8f;
    check(s.after_step() == OpponentAction::Drive, "so it does in a jump");
    s.own.upright = 0.5f;
    check(s.after_step() == OpponentAction::Accident, "on its side");
    check(s.step().speed == 0.0f, "it stops");
    s.step(4.5f);
    check(!s.actions.wants_reset(), "it waits for 5 s");
    s.step(0.6f);
    check(s.actions.wants_reset(), "then it wants to be put back");
    s.actions.reset();
    check(!s.actions.wants_reset() && s.actions.action() == OpponentAction::Drive, "once");

    s.step();
    s.own.wheels_on_ground = 4;
    check(s.after_step() == OpponentAction::Accident, "four wheels on a slope are not enough");
    s.own.upright = 1;
    check(s.after_step() == OpponentAction::Drive && !s.actions.wants_reset(), "back on its wheels it drives on");
}

// From the obstacle on the route to the action and the wished speed.
NFSU_TEST(opponent_reactions_of_the_driver) {
    const TrackData track = long_route();
    const bool backwards = false;
    const Route route(track, backwards);
    const RoadNetwork roads = long_road();
    AiSettings settings;
    settings.max_speed = kFlatOut;
    AiDriver driver(route, settings);
    driver.follow_roads(OpponentPath(roads, route, {0, 1.0f}, BranchChooser(0, 1)), 0);
    std::vector<RoadRacer> cars(2);
    std::vector<RoadObstacle> obstacles;
    driver.set_rivals(&cars, 0);
    driver.set_obstacles(&obstacles);
    VehicleState me;
    me.forward = {1, 0, 0};
    me.velocity = {30, 0, 0};
    me.position = {100, 0, 0};
    const Vec3 side = lateral_axis({1, 0, 0});
    const bool race_running = true;
    const auto step = [&](float beside) {
        me.position.x += 0.5f;
        cars[0].distance = me.position.x;
        cars[0].along = 30;
        cars[0].position = me.position;
        cars[1] = cars[0];
        cars[1].touches.clear();
        cars[1].distance -= 2;
        cars[1].position = me.position + Vec3{-2, 0, 0} + side * beside;
        driver.update(me, kStep, race_running);
        return driver.action();
    };
    step(6);
    cars[0].touches = {1};
    check(step(2) == OpponentAction::JustGotHit && driver.target_speed() == kFlatOut, "hit from behind: no limit");
    cars[0].touches.clear();
    for (int i = 0; i < 60 * 8; ++i) step(200);

    RoadObstacle crossing;
    crossing.distance = me.position.x + 40.5f;
    crossing.lateral = 8;
    crossing.lateral_speed = -7;
    crossing.position = me.position + Vec3{40.5f, 0, 0} + side * 8.0f;
    crossing.side_street_end = crossing.distance + 6.0f;
    obstacles = {crossing};
    check(step(200) == OpponentAction::AvoidCross, "traffic out of a side street");
    obstacles.clear();
    for (int i = 0; i < 60 * 3; ++i) step(200);
    check(driver.action() == OpponentAction::Drive, "past the street it drives on");

    cars[0].wheels_on_ground = 0;
    cars[0].upright = 0;
    check(step(200) == OpponentAction::Accident && driver.target_speed() == 0, "on its side it stops");
    for (int i = 0; i < 60 * 5 + 2; ++i) step(200);
    check(driver.wants_reset(), "and is put back after 5 s");
}

// Traffic knows the side street of exactly the cars that came out of one, and opponents in a race touch each other.
NFSU_TEST_DATA(opponent_reactions_in_a_race) {
    const Fpu24 fpu;  // as in the game, or Windows drives another race
    RaceSetup setup;
    setup.track_id = 1004;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.traffic_level = 3;
    RaceSimulation sim(game_dir, setup);
    const Traffic& traffic = *sim.traffic();
    int hits = 0, crossing = 0, wrong = 0;
    for (int step = 0; step < 60 * 90; ++step) {
        // The opponents work with the traffic before the step.
        std::vector<bool> spawned(traffic.size());
        for (size_t k = 0; k < traffic.size(); ++k) spawned[k] = traffic.car(k).spawn_point >= 0;
        sim.update(RaceSimulation::kStep);
        for (size_t i = sim.humans(); i < sim.racer_count(); ++i)
            hits += sim.racer(i).ai->action() == OpponentAction::JustGotHit;
        for (const RoadObstacle& o : sim.obstacles()) {
            crossing += spawned[o.id];
            wrong += spawned[o.id] != o.side_street_end.has_value();
        }
    }
    check(hits > 0, std::to_string(hits) + " steps after a hit");
    check(crossing > 0 && wrong == 0, std::to_string(crossing) + " sightings of cars out of a side street, " +
                                          std::to_string(wrong) + " with the wrong origin");
}
