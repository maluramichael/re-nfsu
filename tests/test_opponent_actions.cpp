// Pass, Block and Draft of the opponents (game/opponent_actions.h) against the rules of Speed.exe 1.4 (0x44d8b0,
// 0x450730, 0x450ec0, 0x450480), docs/module-dynamics.md "Actions of the opponents".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/road_network.h"
#include "check.h"
#include "fpu24.h"
#include "game/ai_driver.h"
#include "game/opponent_actions.h"
#include "game/race_simulation.h"
#include "game/route.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kEdge = 8.0f;  // m from the line to each edge of the road
constexpr double kLate = 60.0;

bool same(float a, float b) {
    return std::fabs(a - b) < 0.001f;
}

// Twenty nodes, 10 m apart, on a straight road.
std::vector<PathNode> straight_nodes() {
    std::vector<PathNode> out;
    for (int i = 1; i <= 20; ++i) out.push_back({10.0f * float(i), -kEdge, kEdge});
    return out;
}

Neighbour car_at(float gap, float speed, float lateral) {
    Neighbour n;
    n.id = 1;
    n.gap = gap;
    n.speed = speed;
    n.place = {lateral, -kEdge, kEdge};
    return n;
}

// One opponent at 30 m/s on its line and the cars around it.
struct Scene {
    explicit Scene(int aggression = 1) : actions(aggression) { own.speed = 30; }

    OpponentActions::Order step(float dt = kStep) {
        return actions.update({seconds, dt, own, others, nodes, avoiding});
    }
    OpponentAction after_step() {
        step();
        return actions.action();
    }

    OpponentActions actions;
    OpponentBody own;
    std::vector<Neighbour> others;
    std::vector<PathNode> nodes = straight_nodes();
    double seconds = kLate;
    bool avoiding = false;
};

// Does an opponent of this class block the car behind?
bool blocks(const Neighbour& behind, int aggression = 1, double seconds = kLate) {
    Scene s(aggression);
    s.seconds = seconds;
    s.others = {behind};
    return s.after_step() == OpponentAction::Block;
}

// At 22 m/s, the car 20 m ahead brakes with 8 m/s² from 20 m/s: contact within 2 s on the same lane.
Scene braking_car_ahead(float lateral) {
    Scene s;
    s.own.speed = 22;
    s.others = {car_at(20, 20, lateral)};
    s.others[0].accel = -8;
    return s;
}

// Open road along +x, 2000 m, as a route and as a road network with the racing line on the nodes.
TrackData long_route() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.end_node = 21;
    p.spline_points = 21;
    p.length = 2000.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 20; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = n.x;
        d.nodes.push_back(n);
    }
    return d;
}

RoadNetwork long_road() {
    RoadSection s;
    s.racing_line[0] = true;
    for (int i = 0; i <= 200; ++i) {
        RoadNode n;
        n.position = {10.0f * float(i), 0, 0};
        n.forward = {1, 0, 0};
        n.backward = {-1, 0, 0};
        n.width_left = n.width_right = kEdge;
        n.route_distance = n.position.x;
        s.nodes.push_back(n);
    }
    RoadNetwork net;
    net.sections = {s};
    net.section_index[0] = 0;
    return net;
}

// The player drives 15 m behind and 3 m beside the opponent, a parked car stands 35 m ahead on the player's lane.
struct Blocked {
    OpponentAction action = OpponentAction::Drive;
    float target = 0;  // m to the side of the line, towards the player
};
enum class Lane { Free, Parked };
Blocked block_towards_player(int aggression, Lane lane) {
    const TrackData track = long_route();
    const bool backwards = false;
    const Route route(track, backwards);
    const RoadNetwork roads = long_road();
    AiSettings settings;
    settings.aggression = aggression;
    AiDriver driver(route, settings);
    driver.follow_roads(OpponentPath(roads, route, {0, 1.0f}, BranchChooser(0, 1)), 0);
    std::vector<RoadRacer> cars(2);
    std::vector<RoadObstacle> obstacles;
    driver.set_rivals(&cars, 0);
    if (lane == Lane::Parked) driver.set_obstacles(&obstacles);
    VehicleState me;
    me.forward = {1, 0, 0};
    me.position = {100, 0, 0};
    const Vec3 side = lateral_axis({1, 0, 0});
    const bool race_running = true;
    const auto drive = [&](int seconds) {
        for (int step = 0; step < seconds * 60; ++step) {
            cars[0].distance = me.position.x;
            cars[0].along = 30;
            cars[0].position = me.position;
            cars[1] = cars[0];
            cars[1].distance -= 15;
            cars[1].along = 32;
            cars[1].position = me.position + Vec3{-15, 0, 0} + side * 3.0f;
            cars[1].human = true;
            obstacles.assign(1, RoadObstacle{me.position.x + 35.0f, 3.0f});
            driver.update(me, kStep, race_running);
            me.position.x += 0.5f;
        }
    };
    me.velocity = {30, 0, 0};
    drive(14);
    return {driver.action(), dot(driver.target_point() - me.position, side)};
}

}  // namespace

NFSU_TEST(opponent_block_starts_and_ends) {
    Neighbour player = car_at(-15, 32, 3);
    player.human = true;
    check(blocks(player), "class 1 blocks the player behind");
    check(!blocks(player, -1), "without a class nobody blocks");
    check(!blocks(player, 1, 11.9), "not in the first 12 s of the race");
    player.speed = 30;
    check(blocks(player), "the player is blocked within 35 m without closing in");
    player.gap = -40;
    check(!blocks(player), "but not at 40 m");
    player.gap = -15;
    player.speed = 24;
    check(!blocks(player), "and not while falling back by 6 m/s");
    player.speed = 32;
    player.place.lateral = kEdge + 0.5f;
    check(!blocks(player), "nor beside the road");
    check(!blocks(car_at(-15, 32, 3)), "an opponent that needs 5 s to get alongside is ignored");
    check(blocks(car_at(-15, 42, 3)), "one that needs less than 2 s is blocked");

    Scene s;
    s.others = {car_at(-15, 42, 3)};
    check(s.after_step() == OpponentAction::Block, "it blocks");
    s.others[0].speed = 30;
    const OpponentActions::Order order = s.step();
    check(s.actions.action() == OpponentAction::Drive && !order.offsets.empty() && order.offsets.back() == 0,
          "and goes back to the line when the other one no longer closes in");
}

NFSU_TEST(opponent_block_offset) {
    Scene s;
    s.others = {car_at(-15, 42, 3)};
    std::vector<float> way = s.step().offsets;
    check(way.size() == 20 && same(way[0], 1) && same(way[1], 2) && same(way[2], 3) && same(way[19], 3),
          "1 m per node to the lane of the car behind");
    s.others[0].place.lateral = 7.5f;
    way = s.step().offsets;
    check(same(way[19], kEdge - 2), "half a car and 1 m stay free to the edge");
    s.own.lateral = -3;
    way = s.step().offsets;
    check(same(way[0], -2), "it starts where the car is, when that is 2 m or more beside the line");
}

NFSU_TEST(opponent_actions_by_rank) {
    for (const int aggression : {0, 1, 2}) {
        Scene s(aggression);
        s.others = {car_at(-15, 42, 3)};
        s.avoiding = true;
        check((s.after_step() == OpponentAction::Block) == (aggression == 2),
              "class " + std::to_string(aggression) + ": Avoid ranks above Block only for classes 0 and 1");
    }
    Scene s = braking_car_ahead(0);
    check(s.after_step() == OpponentAction::Pass, "passing");
    s.others.push_back(car_at(-15, 42, 3));
    s.others[1].id = 2;
    check(s.after_step() == OpponentAction::Pass, "the same rank does not replace it");
    s.avoiding = true;
    check(s.after_step() == OpponentAction::Drive, "Avoid does");
}

NFSU_TEST(opponent_pass_starts) {
    check(braking_car_ahead(0).after_step() == OpponentAction::Pass, "the car ahead brakes: pass");
    Scene s = braking_car_ahead(0);
    s.seconds = 4.9;
    check(s.after_step() == OpponentAction::Drive, "not in the first 5 s of the race");
    s = braking_car_ahead(0);
    s.others[0].accel = 0;
    check(s.after_step() == OpponentAction::Drive, "not without more acceleration than the car ahead");
    s.own.accel = 8;
    check(s.after_step() == OpponentAction::Pass, "but out of a corner");
    s = braking_car_ahead(0);
    s.others[0].gap = 31;
    check(s.after_step() == OpponentAction::Drive, "3 s x (-2 + 1.5 x 8) m/s reach 30 m, not 31");
}

NFSU_TEST(opponent_pass_side_and_offset) {
    // Contact within 2 s on the line, so the way leads past the car.
    Scene s = braking_car_ahead(1);
    const std::vector<float> left = s.step().offsets;
    // Both half widths and 2 m left of a car that is 1 m to the right.
    check(!left.empty() && same(*std::min_element(left.begin(), left.end()), -3), "past it on the left");
    s = braking_car_ahead(-0.5f);
    s.own.lateral = 1.75f;
    const std::vector<float> right = s.step().offsets;
    check(!right.empty() && same(*std::max_element(right.begin(), right.end()), 3.5f), "past it on the right");
    s.own.lateral = 5;
    s.step();
    const std::vector<float> stays = s.step().offsets;
    check(*std::max_element(stays.begin(), stays.end()) <= 5, "with room enough it does not move further out");
    s = braking_car_ahead(0);
    s.own.speed = 30;
    check(s.after_step() == OpponentAction::Drive, "no pass when the car cannot swerve that fast");

    s = braking_car_ahead(5);
    const std::vector<float> line = s.step().offsets;
    check(s.actions.action() == OpponentAction::Pass &&
              std::all_of(line.begin(), line.end(), [](float o) { return o == 0; }),
          "a fast car stays on its line when that is free");
}

NFSU_TEST(opponent_pass_ends) {
    Scene s = braking_car_ahead(0);
    s.step();
    s.others[0] = car_at(-14, 25, 0);  // 9.4 m between the bumpers
    s.step(3.0f);
    check(s.actions.action() == OpponentAction::Pass, "not yet 10 m ahead of the other one");
    s.others[0].gap = -15;
    check(s.after_step() == OpponentAction::Drive, "past 3 s and 10 m it is over");

    s = braking_car_ahead(0);
    s.step();
    s.others[0] = car_at(-15, 25, 0);
    s.step(2.9f);
    check(s.actions.action() == OpponentAction::Pass, "at least 3 s");
    s = braking_car_ahead(0);
    s.step();
    s.others[0] = car_at(100, 40, 0);
    s.step(4.9f);
    check(s.actions.action() == OpponentAction::Pass, "a car that gets away is given up");
    s.step(0.2f);
    check(s.actions.action() == OpponentAction::Drive, "after 5 s");
}

NFSU_TEST(opponent_draft) {
    Scene s = braking_car_ahead(0);
    s.step();
    Neighbour lead = car_at(5, 20, 0.5f);
    lead.id = 7;
    s.others = {lead};
    OpponentActions::Order order = s.step();
    check(s.actions.action() == OpponentAction::Draft && same(order.speed_limit, 20 - 15),
          "the passed car is out of the race: 20 m/s minus the gap slower than the next one");
    check(!order.offsets.empty() && order.offsets.back() == 0, "back on the line");
    s.others[0].gap = 6;
    check(s.step().speed_limit == OpponentActions::kNoLimit, "not from 6 m on");
    s.others[0] = lead;
    s.others[0].place.lateral = 2.1f;
    check(s.step().speed_limit == OpponentActions::kNoLimit, "nor beside it");
    s.others = {car_at(-15, 42, 3)};
    check(s.after_step() == OpponentAction::Block, "any action with a higher rank ends it");
    s = braking_car_ahead(0);
    s.others[0] = lead;
    check(s.after_step() != OpponentAction::Draft, "never without a pass before");
}

NFSU_TEST(opponent_block_and_traffic) {
    const Blocked free = block_towards_player(1, Lane::Free);
    check(free.action == OpponentAction::Block && free.target > 0.9f, "the driver steers at the lane of the player");
    for (const int aggression : {0, 1})
        check(block_towards_player(aggression, Lane::Parked).action == OpponentAction::Drive,
              "class " + std::to_string(aggression) + " leaves the lane to the traffic");
    check(block_towards_player(2, Lane::Parked).action == OpponentAction::Block, "class 2 keeps blocking");
}

// The three opponents of a race pass and block.
NFSU_TEST_DATA(opponent_actions_in_a_race) {
    const Fpu24 fpu;  // as in the game, or Windows drives another race
    RaceSetup setup;
    setup.track_id = 1104;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    int steps[4] = {}, passes = 0;
    std::vector<OpponentAction> before(sim.racer_count(), OpponentAction::Drive);
    for (int step = 0; step < 60 * 90; ++step) {
        sim.update(RaceSimulation::kStep);
        for (size_t i = 1; i < sim.racer_count(); ++i) {
            const OpponentAction now = sim.racer(i).ai->action();
            ++steps[size_t(now)];
            passes += now == OpponentAction::Pass && before[i] != now;
            before[i] = now;
        }
    }
    char text[160];
    std::snprintf(text, sizeof(text), "steps driving %d, drafting %d, passing %d (%d times), blocking %d", steps[0],
                  steps[1], steps[2], passes, steps[3]);
    check(passes > 0 && steps[3] > 0 && steps[0] > 0, text);
}
