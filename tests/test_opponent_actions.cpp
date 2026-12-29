// Avoid, Pass, Block and Draft of the opponents (game/opponent_actions.h) against the rules of Speed.exe 1.4 (0x44d8b0,
// 0x44f8a0, 0x450730, 0x450ec0, 0x450480), docs/module-dynamics.md "Actions of the opponents".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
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
    for (int i = 1; i <= 20; ++i) out.push_back({10.0f * float(i), -kEdge, kEdge, 0, 0});
    return out;
}

Neighbour car_at(float gap, float speed, float lateral) {
    Neighbour n;
    n.id = 1;
    n.gap = gap;
    n.speed = speed;
    n.place = {lateral, -kEdge, kEdge, 0};
    return n;
}

// One opponent at 30 m/s on its line and the cars around it.
struct Scene {
    explicit Scene(int aggression = 1) : actions({aggression}) { own.speed = 30; }

    OpponentActions::Order step(float dt = kStep) {
        const OpponentActions::Order order = actions.update({seconds, dt, own, others, nodes});
        for (size_t i = 0; i < order.offsets.size(); ++i) nodes[i].offset = order.offsets[i];
        return order;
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
};

// Does an opponent of this class block the car behind?
bool blocks(const Neighbour& behind, int aggression = 1, double seconds = kLate) {
    Scene s(aggression);
    s.seconds = seconds;
    s.others = {behind};
    return s.after_step() == OpponentAction::Block;
}

// At 22 m/s, the car 29 m ahead brakes with 8 m/s² from 20 m/s: within reach of Pass, but no contact in the next 2 s,
// or Avoid would take over.
Scene braking_car_ahead(float lateral) {
    Scene s;
    s.own.speed = 22;
    s.others = {car_at(29, 20, lateral)};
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
enum class Verge { Free, Parked };
Blocked block_towards_player(int aggression, Verge verge) {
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
    if (verge == Verge::Parked) driver.set_obstacles(&obstacles);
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
            RoadObstacle parked;
            parked.distance = me.position.x + 35.0f;
            parked.lateral = 3.0f;
            parked.position = me.position + Vec3{35.0f, 0, 0} + side * 3.0f;
            obstacles.assign(1, parked);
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
    // A car behind to block and a slower one ahead at the same time.
    for (const int aggression : {0, 1, 2}) {
        Scene s(aggression);
        s.others = {car_at(-15, 42, 3)};
        s.step();
        s.others.push_back(car_at(18, 20, 2));
        s.others[1].id = 2;
        check((s.after_step() == OpponentAction::Block) == (aggression == 2),
              "class " + std::to_string(aggression) + ": Avoid ranks above Block only for classes 0 and 1");
    }
    Scene s = braking_car_ahead(5);
    check(s.after_step() == OpponentAction::Pass, "passing");
    s.others.push_back(car_at(-15, 42, 3));
    s.others[1].id = 2;
    check(s.after_step() == OpponentAction::Pass, "the same rank does not replace it");
    s.others.push_back(car_at(15, 15, 0));
    s.others[2].id = 3;
    check(s.after_step() == OpponentAction::Avoid, "Avoid does");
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
    // Below 20 m/s it looks for a side at once, above it stays on the line as long as that is free.
    const auto slow = [](float lateral) {
        Scene s = braking_car_ahead(lateral);
        s.own.speed = 15;
        s.others[0].speed = 13;
        return s;
    };
    Scene s = slow(1.25f);
    const std::vector<float> left = s.step().offsets;
    // Both half widths and 2 m left of a car that is 1.25 m to the right.
    check(!left.empty() && same(*std::min_element(left.begin(), left.end()), -2.75f), "past it on the left");
    s = slow(-0.5f);
    s.own.lateral = 1.75f;
    const std::vector<float> right = s.step().offsets;
    check(!right.empty() && same(*std::max_element(right.begin(), right.end()), 3.5f), "past it on the right");
    s.own.lateral = 5;
    s.step();
    const std::vector<float> stays = s.step().offsets;
    check(*std::max_element(stays.begin(), stays.end()) <= 5, "with room enough it does not move further out");

    s = braking_car_ahead(0);
    const std::vector<float> line = s.step().offsets;
    check(s.actions.action() == OpponentAction::Pass &&
              std::all_of(line.begin(), line.end(), [](float o) { return o == 0; }),
          "a fast car stays on its line when that is free");
}

NFSU_TEST(opponent_pass_nitrous) {
    Scene s = braking_car_ahead(0);
    check(s.step().nitrous, "a shot of nitrous to pass");
    s.others[0].speed = 16;
    s.others[0].gap = 45;
    check(!s.step().nitrous && s.actions.action() == OpponentAction::Pass, "not at 6 m/s of difference");
    s.others[0] = car_at(-6, 20, 3);
    check(!s.step().nitrous, "nor when it is past");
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

NFSU_TEST(opponent_avoid_starts) {
    const auto avoids = [](const Neighbour& other, float attention = 1.0f) {
        Scene s;
        s.actions = OpponentActions({1, attention});
        s.others = {other};
        return s.after_step() == OpponentAction::Avoid;
    };
    check(avoids(car_at(18, 20, 0)), "a slower car on the way: contact in 1.3 s");
    check(!avoids(car_at(30, 20, 0)), "not yet at 2.5 s");
    check(!avoids(car_at(18, 20, 5)), "nor for one beside the way");
    check(!avoids(car_at(18, 31, 0)), "nor for a faster one");
    Neighbour traffic = car_at(90, -20, 0);
    check(avoids(traffic), "oncoming, contact in 1.7 s");
    traffic = car_at(18, 20, 2.2f);
    check(!avoids(traffic), "20 cm beside a racer");
    traffic.traffic = true;
    check(avoids(traffic), "but traffic counts as 1.3 times as wide");
    traffic = car_at(40, 0, 8);
    traffic.traffic = true;
    traffic.side_speed = -7;
    check(avoids(traffic), "traffic from the side");
    traffic.other_level = true;
    check(!avoids(traffic), "not on a bridge");
    check(!avoids(car_at(18, 20, 0), 0.0f), "a driver without attention sees nothing");
}

NFSU_TEST(opponent_avoid_side_and_offset) {
    const auto farthest = [](Scene s) {
        s.step();
        const std::vector<float> way = s.step().offsets;
        const auto [left, right] = std::minmax_element(way.begin(), way.end());
        return -*left > *right ? *left : *right;
    };
    Scene s;
    s.others = {car_at(18, 20, 1)};
    check(same(farthest(s), 5), "both half widths and 2 m beside it, on the right when both sides are open");
    s.others = {car_at(18, 20, 1.5f)};
    check(same(farthest(s), -2.5f), "on the left when there is no room on the right");
    s.others = {car_at(18, 20, -1)};
    check(same(farthest(s), 3), "the same offset on the right");
    s.others = {car_at(18, 20, 0.5f)};
    s.others[0].human = true;
    check(same(farthest(s), 4), "1.5 m beside the player");
    s.others = {car_at(18, 20, 0), car_at(20, 20, 4)};
    s.others[1].id = 2;
    check(farthest(s) < 0, "the other side when somebody drives on the first one");
}

NFSU_TEST(opponent_avoid_brakes) {
    Scene s;
    for (PathNode& n : s.nodes) n.left = -1.5f, n.right = 1.5f;
    s.others = {car_at(18, 25, 0)};
    s.others[0].place = {0, -1.5f, 1.5f, 0};
    s.own.speed = 40;
    check(same(s.step().speed_limit, 24.9f), "no room: 0.1 m/s slower than the car ahead");
    s.others[0].speed = 5;
    s.others[0].traffic = true;
    check(same(s.step().speed_limit, 20), "for traffic never below 20 m/s");
    s.own.speed = 15;
    const OpponentActions::Order order = s.step();
    check(order.speed_limit == OpponentActions::kNoLimit && std::fabs(order.offsets.back()) > 0.4f,
          "up to 20 m/s it squeezes along the edge");

    // A standing car on a wide road wants 7 m: too sharp a swerve in 0.4 s.
    s = Scene();
    for (PathNode& n : s.nodes) n.left = -20, n.right = 20;
    s.own.speed = 25;
    s.others = {car_at(30, 0, 0)};
    s.others[0].place = {0, -20, 20, 0};
    check(s.step().speed_limit == 0, "no way that sharp, it stops");

    // The second car closes the side it goes past the first one.
    for (const double seconds : {8.0, 13.0}) {
        s = Scene();
        s.seconds = seconds;
        s.others = {car_at(18, 20, 1)};
        s.step();
        s.others.push_back(car_at(18, 20, 5));
        s.others[1].id = 2;
        const bool changes = s.step().offsets[1] < 0;
        check(changes == (seconds > 12), "in the first 12 s it keeps to the side it took, later it looks again");
    }
}

NFSU_TEST(opponent_avoid_ends) {
    Scene s;
    s.others = {car_at(18, 20, 1)};
    s.step();
    s.others[0].gap = -10;
    s.step(2.9f);
    check(s.actions.action() == OpponentAction::Avoid, "it started with a clear way and lasts 3 s");
    s.step(0.2f);
    check(s.actions.action() == OpponentAction::Drive, "then it is over");
    check(s.step(0.1f).offsets.back() == 0, "and leads back to the line");

    s = Scene();
    s.others = {car_at(18, 20, 1)};
    s.step();
    s.others[0].gap = 8;
    s.step(3.1f);
    check(s.actions.action() == OpponentAction::Avoid, "it goes on while the car is still beside or ahead");
}

NFSU_TEST(opponent_draft) {
    Scene s = braking_car_ahead(0);
    s.step();
    Neighbour lead = car_at(5, 22, 0.5f);
    lead.id = 7;
    s.others = {lead};
    OpponentActions::Order order = s.step();
    check(s.actions.action() == OpponentAction::Draft && same(order.speed_limit, 22 - 15),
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
    const Blocked free = block_towards_player(1, Verge::Free);
    check(free.action == OpponentAction::Block && free.target > 0.9f, "the driver steers at the lane of the player");
    for (const int aggression : {0, 1})
        check(block_towards_player(aggression, Verge::Parked).action == OpponentAction::Avoid,
              "class " + std::to_string(aggression) + " goes round the traffic");
    check(block_towards_player(2, Verge::Parked).action == OpponentAction::Block, "class 2 keeps blocking");
}

// The racers that get past another one while they avoid: slower and close ahead when Avoid starts, behind when it ends,
// and nobody was put back on the road in between.
class Overtakes {
public:
    explicit Overtakes(const RaceSimulation& sim) : sim_(sim), slower_(sim.racer_count()) {}

    void step() {
        for (size_t i = sim_.humans(); i < sim_.racer_count(); ++i) {
            const bool avoids = sim_.racer(i).ai->action() == OpponentAction::Avoid;
            if (avoids && !avoided_.count(i)) slower_[i] = slower_ahead(i);
            if (!avoids && avoided_.count(i))
                count_ += int(std::count_if(slower_[i].begin(), slower_[i].end(),
                                            [&](size_t other) { return ahead(other, i) < 0; }));
            if (avoids)
                avoided_.insert(i);
            else
                avoided_.erase(i);
        }
    }
    void put_back(size_t racer) {
        for (std::vector<size_t>& cars : slower_) cars.erase(std::remove(cars.begin(), cars.end(), racer), cars.end());
        slower_[racer].clear();
    }
    [[nodiscard]] int count() const { return count_; }

private:
    [[nodiscard]] float ahead(size_t other, size_t i) const {  // m
        const float laps = sim_.race().racer(other).progress - sim_.race().racer(i).progress;
        return laps * sim_.race().route().length();
    }
    [[nodiscard]] std::vector<size_t> slower_ahead(size_t i) const {
        std::vector<size_t> out;
        for (size_t other = 0; other < sim_.racer_count(); ++other) {
            const float gap = other == i ? 0.0f : ahead(other, i);
            if (gap > 0 && gap < 60 && sim_.state_of(other).speed() < sim_.state_of(i).speed()) out.push_back(other);
        }
        return out;
    }

    const RaceSimulation& sim_;
    std::vector<std::vector<size_t>> slower_;  // by racer
    std::set<size_t> avoided_;
    int count_ = 0;
};

// The three opponents of a race pass and block, and overtake slower racers.
NFSU_TEST_DATA(opponent_actions_in_a_race) {
    const Fpu24 fpu;  // as in the game, or Windows drives another race
    RaceSetup setup;
    setup.track_id = 1104;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    std::map<OpponentAction, int> steps, starts;
    std::vector<OpponentAction> before(sim.racer_count(), OpponentAction::Drive);
    Overtakes overtakes(sim);
    for (int step = 0; step < 60 * 90; ++step) {
        sim.update(RaceSimulation::kStep);
        for (const RaceEvent& e : sim.take_events())
            if (e.type == RaceEventType::Reset) overtakes.put_back(size_t(e.racer));
        overtakes.step();
        for (size_t i = 1; i < sim.racer_count(); ++i) {
            const OpponentAction now = sim.racer(i).ai->action();
            ++steps[now];
            starts[now] += before[i] != now;
            before[i] = now;
        }
    }
    char text[200];
    std::snprintf(text, sizeof(text), "%d passes, %d times avoiding, blocking for %d steps, driving for %d",
                  starts[OpponentAction::Pass], starts[OpponentAction::Avoid], steps[OpponentAction::Block],
                  steps[OpponentAction::Drive]);
    check(starts[OpponentAction::Pass] > 0 && starts[OpponentAction::Avoid] > 0 && steps[OpponentAction::Block] > 0 &&
              steps[OpponentAction::Drive] > 0,
          text);
    check(overtakes.count() > 0, std::to_string(overtakes.count()) + " slower racers overtaken while avoiding");
}
