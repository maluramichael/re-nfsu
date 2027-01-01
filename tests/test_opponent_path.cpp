// Way and steering of the opponents (game/opponent_path.h, game/opponent_steering.h) against the rule of Speed.exe 1.4
// (0x44cf30, 0x45c370, 0x462840, 0x45fb30, 0x45e970), docs/module-dynamics/opponents.md "Racing lines of the
// opponents".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/road_network.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/opponent_path.h"
#include "game/opponent_steering.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kLine = 2;
constexpr bool kReverse = false;
constexpr float kLineOffset = 3.0f;  // m to the right of the node
constexpr double kLate = 20.0;       // s, branches are open

bool same(float a, float b) {
    return std::fabs(a - b) < 0.001f;
}

// Open road along +x, 400 m.
TrackData straight() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.end_node = 5;
    p.spline_points = 5;
    p.length = 400.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 4; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = n.x;
        d.nodes.push_back(n);
    }
    return d;
}

RoadSection section(int id, float x, float y) {
    RoadSection s;
    s.id = id;
    s.racing_line[kLine] = true;
    for (int i = 0; i < 40; ++i) {
        RoadNode n;
        n.position = {x + 10.0f * float(i), y, 0};
        n.forward = {1, 0, 0};
        n.backward = {-1, 0, 0};
        n.width_left = n.width_right = 8;
        n.route_distance = n.position.x;
        n.line_offset[kLine] = kLineOffset;
        s.nodes.push_back(n);
    }
    return s;
}

// Section 0 along y = 0, section 1 at y = 6 (to the left) from x = 100 on, a branch at x = 100.
RoadNetwork fork(BranchKind kind) {
    RoadNetwork net;
    net.sections = {section(0, 0, 0), section(1, 100, 6)};
    net.section_index[0] = 0;
    net.section_index[1] = 1;
    RoadLink link;
    link.from_node = 10;
    link.to_section = 1;
    link.to_node = 1;
    link.racer_kind = uint8_t(kind);
    net.links.push_back(link);
    net.sections[0].nodes[10].link[0] = 0;
    return net;
}

constexpr OpponentCar kCar{kLine, 1.0f};

RoadLink link_of(BranchKind kind) {
    RoadLink l;
    l.racer_kind = uint8_t(kind);
    return l;
}

int taken(BranchKind kind, float chance, double seconds) {
    BranchChooser chooser(chance, 7);
    int yes = 0;
    for (size_t i = 0; i < 1000; ++i) yes += chooser.take(i, link_of(kind), seconds);
    return yes;
}

constexpr bool kInGear = true;

}  // namespace

NFSU_TEST(opponent_path_points_of_the_line) {
    const TrackData track = straight();
    const Route route(track, kReverse);
    const RoadNetwork roads = fork(BranchKind::Never);
    OpponentPath path(roads, route, kCar, BranchChooser(0, 1));
    path.update({{1, -4, 0}, {20, 0, 0}, 0});
    check(path.valid() && same(path.ahead({1, -4, 0}, 59).y, -3), "less than 2 m beside the line: straight onto it");
    check(same(path.lateral_at(60), kLineOffset), "the line is 3 m right of the nodes");

    OpponentPath wide(roads, route, kCar, BranchChooser(0, 1));
    wide.update({{1, 1, 0}, {20, 0, 0}, 0});  // 4 m left of the line
    check(same(wide.lateral_at(10), 0) && same(wide.lateral_at(20), 1) && same(wide.lateral_at(40), 3) &&
              same(wide.lateral_at(60), 3),
          "further away: 1 m closer with every node");

    OpponentPath outside(roads, route, kCar, BranchChooser(0, 1));
    outside.update({{1, 9, 0}, {20, 0, 0}, 0});
    check(same(outside.lateral_at(10), -6), "never closer to the edge than half a car");
}

NFSU_TEST(opponent_path_points_are_even) {
    const TrackData track = straight();
    const Route route(track, kReverse);
    RoadNetwork roads = fork(BranchKind::Never);
    RoadNode& bend = roads.sections[0].nodes[3];
    bend.position.x = 34;  // 14 m from the node before, 6 m to the one after
    bend.line_offset[kLine] = 7;
    OpponentPath path(roads, route, kCar, BranchChooser(0, 1));
    const Vec3 car{1, -3, 0};
    path.update({car, {20, 0, 0}, 0});
    float lowest = 0;
    for (int i = 10; i < 600; ++i) lowest = std::min(lowest, path.ahead(car, 0.1f * float(i)).y);
    check(lowest > -6.5f && lowest < -4.0f, "0x459980: the points at equal distances cut the bend at y = -7");
}

NFSU_TEST(opponent_path_over_a_branch) {
    const TrackData track = straight();
    const Route route(track, kReverse);
    const RoadNetwork roads = fork(BranchKind::Follow);
    OpponentPath path(roads, route, kCar, BranchChooser(0, 1));
    path.update({{61, -3, 0}, {40, 0, 0}, kLate});
    // The old line is 6 m right of the new one: 0.4 m less with every node of 10 m.
    check(same(path.lateral_at(100), 3) && same(path.lateral_at(110), 3) && same(path.lateral_at(120), 2.6f) &&
              same(path.lateral_at(140), 1.8f),
          "the old line runs into the new one, 0.04 m per metre");
    const RoadNetwork closed = fork(BranchKind::DeadEnd);
    OpponentPath end(closed, route, kCar, BranchChooser(0, 1));
    end.update({{61, -3, 0}, {40, 0, 0}, kLate});
    check(same(end.ahead({61, -3, 0}, 60).x, 121), "past the last point it goes straight on");
    end.update({{99, -3, 0}, {40, 0, 0}, kLate});
    check(!end.valid(), "no way at a dead end");
}

NFSU_TEST(opponent_path_never_leads_back) {
    const TrackData track = straight();
    const Route route(track, kReverse);
    RoadNetwork roads = fork(BranchKind::Follow);
    for (RoadNode& n : roads.sections[1].nodes) n.position.x -= 18;  // the new road starts 8 m behind the branch
    OpponentPath path(roads, route, kCar, BranchChooser(0, 1));
    const Vec3 car{61, -3, 0};
    path.update({car, {40, 0, 0}, kLate});
    float x = car.x;
    bool forward = true;
    for (int d = 1; d < 80; ++d) {
        const float next = path.ahead(car, float(d)).x;
        forward = forward && next > x;
        x = next;
    }
    check(forward, "a point less than 20 m behind the last one is left out");
}

NFSU_TEST(opponent_branches_of_the_skill) {
    check(taken(BranchKind::Follow, 0, 0) == 1000, "kind 2 always");
    check(taken(BranchKind::Never, 1, kLate) + taken(BranchKind::Closed, 1, kLate) +
                  taken(BranchKind::Detour, 1, kLate) ==
              0,
          "kinds 1, 5 and 7 never");
    check(taken(BranchKind::Shortcut, 1, 12) == 0 && taken(BranchKind::Half, 1, 12) == 0, "no choice for 12 s");
    const int some = taken(BranchKind::Shortcut, 0.35f, kLate), half = taken(BranchKind::Half, 0, kLate);
    check(some > 300 && some < 400, "kind 0 with the chance of the skill");
    check(half > 450 && half < 550, "kind 4 half of the time");

    BranchChooser chooser(0.5f, 3);
    std::vector<bool> first;
    first.reserve(8);
    for (size_t i = 0; i < 8; ++i) first.push_back(chooser.take(i, link_of(BranchKind::Shortcut), kLate));
    bool stays = true;
    for (size_t round = 0; round < 20; ++round)
        for (size_t i = 0; i < 8; ++i)
            stays = stays && chooser.take(i, link_of(BranchKind::Shortcut), kLate) == first[i];
    check(stays && std::count(first.begin(), first.end(), true) % 8 != 0, "a branch is decided once");
}

NFSU_TEST(opponent_steering_controller) {
    check(same(opponent_look_ahead(0), 7.2f) && same(opponent_look_ahead(160), 50.31f), "look-ahead at both ends");
    check(same(opponent_look_ahead(160.0f / 9.0f), 10.8f), "and at the second value");

    VehicleState car;
    car.velocity = {40, 0, 0};
    const auto settled = [&](int car_class, Vec3 target, float sign = 1) {
        OpponentSteering s(car_class);
        float angle = 0;
        for (int i = 0; i < 60; ++i) angle = s.update(car, target, sign, kStep);
        return angle;
    };
    // 0.1 rad to the left at 40 m/s: gain 0.13975 for the error, 3 * 0.27275 for the integral of five frames / 30.
    const Vec3 target{100 * std::cos(0.1f), 100 * std::sin(0.1f), 0};
    check(std::fabs(settled(0, target) - 0.1f * (0.13975f + 3 * 0.27275f * 5 / 30)) < 0.0002f, "steady error, class 0");
    check(std::fabs(settled(3, target) - 0.1f * (1.2f * 0.13975f + 3 * 0.27275f * 5 / 30)) < 0.0002f, "class 3");
    check(same(settled(0, {100, 0, 0}), 0) && settled(0, {target.x, -target.y, 0}) < 0, "straight on, right");
    check(same(settled(0, target, -1), -settled(0, target)), "mirrored for a car that rolls backwards");
    car.just_hit_wall = true;
    check(same(settled(0, target), 0.7853982f) && same(settled(0, {100, 0, 0}), 0), "0x45f200: full lock off a wall");
    car.just_hit_wall = false;

    OpponentSteering s(0);
    car.velocity = {80, 0, 0};
    // At 80 m/s the rate is 0.205 * 4 parts of 45 degrees per second.
    check(std::fabs(s.update(car, {0, 100, 0}, 1, kStep) - 0.205f * 4 * 0.7853982f * kStep) < 0.0001f, "limited rate");
}

// Track 1001 with the lines of the file: the opponents drive close to the line of their class.
NFSU_TEST_DATA(opponent_path_in_a_race) {
    const Fpu24 fpu;  // as in the game, or Windows drives another race
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"GOLF", "MIATA", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    int checked = 0, off = 0;
    std::vector<int> acted(sim.racer_count(), 0);  // last step of an action
    double sum = 0;
    for (int step = 0; step < 60 * 90; ++step) {
        sim.update(RaceSimulation::kStep);
        for (size_t i = 1; i < sim.racer_count(); ++i)
            if (sim.racer(i).ai->action() != OpponentAction::Drive) acted[i] = step;
        for (size_t i = 1; i < sim.racer_count() && step > 60 * 15 && step % 30 == 0; ++i) {
            if (step - acted[i] < 60 * 3) continue;  // passed or blocked beside the line, or on the way back
            const std::optional<float> lateral = sim.racer(i).ai->beside_line(sim.state_of(i).position);
            if (!lateral) continue;
            const float beside = std::fabs(*lateral);
            sum += double(beside);
            off += beside > 5.0f;
            ++checked;
        }
    }
    char text[120];
    std::snprintf(text, sizeof(text), "%.2f m beside the line on average, %d of %d more than 5 m", sum / checked, off,
                  checked);
    check(checked > 100 && sum / checked < 1.5 && off * 20 < checked, text);
}

NFSU_TEST_DATA(opponent_wall_hit) {
    // What a computer driver answers with full lock (0x45f200): a wall hit not older than 0.2 s whose impulses add up
    // to more than 10, until 0.3 s without one. Only with the full physics.
    const FlatGround ground;
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& rx7 = find_car_info(infos, "RX7");
    const auto hit = [](Vehicle& v, float speed) {
        v.glide({0, 0, 0}, 0, speed, kInGear);
        v.step({}, 1.0f / 60.0f);
        return v.resolve_contact({-1, 0, 0}, 0.01f);
    };
    Vehicle v(rx7, ground);
    const float soft = hit(v, 3.0f);
    check(soft > 0 && soft < 10 && !v.just_hit_wall(), "soft hit, impulse " + std::to_string(soft));
    const float hard = hit(v, 20.0f);
    check(hard > 10 && v.just_hit_wall(), "hard hit, impulse " + std::to_string(hard));
    for (int i = 0; i < 11; ++i) v.step({}, 1.0f / 60.0f);
    check(v.just_hit_wall(), "still after 0.18 s");
    for (int i = 0; i < 3; ++i) v.step({}, 1.0f / 60.0f);
    check(!v.just_hit_wall(), "over after 0.23 s");

    Vehicle twice(rx7, ground);
    twice.glide({0, 0, 0}, 0, 4.0f, kInGear);
    twice.step({}, 1.0f / 60.0f);
    const float first = twice.resolve_contact({-1, 0, 0}, 0.01f);
    const bool once = twice.just_hit_wall();
    VehicleMotion again = twice.motion();
    again.velocity = {4.0f, 0, 0};
    twice.set_motion(again);
    const float second = twice.resolve_contact({-1, 0, 0}, 0.01f);
    check(!once && first + second > 10 && twice.just_hit_wall(),
          std::to_string(first) + " and " + std::to_string(second) + " add up");

    Vehicle simple(rx7, ground);
    hit(simple, 20.0f);
    simple.set_mover(Mover::Mellow);
    check(!simple.just_hit_wall(), "the simple physics knows no full lock");
}
