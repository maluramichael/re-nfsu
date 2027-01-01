// Target speed and pedals of the opponents (game/opponent_pace.h) against the rule of Speed.exe 1.4 (0x44c550,
// 0x45fc90), docs/module-dynamics/opponents.md "Corner and brake limits of the opponents".
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/opponent_pace.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr int kLine = 2;
constexpr bool kForward = false, kBackward = true;  // Route: reverse
constexpr float kSpacing = 10.0f;

bool same(float a, float b) {
    return std::fabs(a - b) < 0.001f;
}

// Straight open road along +x, 200 m.
TrackData road() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.end_node = 3;
    p.spline_points = 3;
    p.length = 200.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 2; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = n.x;
        d.nodes.push_back(n);
    }
    return d;
}

// One section with a node every 10 m from 0 on, these speeds on the line kLine of both directions.
RoadNetwork nodes(const std::vector<int>& speeds) {
    RoadNetwork net;
    RoadSection s;
    s.racing_line[kLine] = s.racing_line[kRacingLines + kLine] = true;
    for (size_t i = 0; i < speeds.size(); ++i) {
        RoadNode n;
        n.position = {kSpacing * float(i), 0, 0};
        n.forward = {1, 0, 0};
        n.backward = {-1, 0, 0};
        n.route_distance = n.position.x;
        n.line_speed[kLine] = n.line_speed[kRacingLines + kLine] = uint8_t(speeds[i]);
        s.nodes.push_back(n);
    }
    net.sections.push_back(s);
    net.section_index[0] = 0;
    return net;
}

RacerAiTuning tuning(float factor, int reach, float interval) {
    RacerAiTuning t;
    const auto bits = uint32_t(reach);
    for (size_t skill = 0; skill < 10; ++skill) {
        t.v[224 + 21 * skill + 5] = factor;
        std::memcpy(&t.v[224 + 21 * skill + 20], &bits, sizeof(bits));
    }
    t.v[520] = interval;
    return t;
}

}  // namespace

NFSU_TEST(opponent_pace_speed_of_node) {
    const TrackData track = road();
    const Route route(track, kForward);
    const RoadPace pace(nodes({60, 50, 0, 20, 40}), route, kLine);
    check(same(pace.speed({12, 1, 0}, 12), 50), "the speed of the closest node counts");
    check(same(pace.speed({12, 1, 0}, 12, 2), 20), "two nodes on: the corner is seen earlier");
    check(same(pace.speed({12, 1, 0}, 12, -5), 60) && same(pace.speed({12, 1, 0}, 12, 9), 40),
          "the ends of the section hold the shift");
    check(same(pace.speed({20, 0, 0}, 20), RoadPace::kDefaultSpeed), "a node without a speed gives 30 m/s");

    const Route back(track, kBackward);
    const RoadPace reverse(nodes({60, 50, 0, 20, 40}), back, kLine);
    check(same(reverse.speed({31, 0, 0}, 169), 20), "the same node in reverse");
    check(same(RoadPace(RoadNetwork{}, route, kLine).speed({}, 0), RoadPace::kDefaultSpeed), "no road network");
}

NFSU_TEST(opponent_pace_skill_and_rubber_band) {
    const TrackData track = road();
    const Route route(track, kForward);
    const RoadPace road_pace(nodes({10, 11, 12, 13, 14, 15, 16, 17, 18, 19}), route, kLine);
    constexpr int kReach = 2;
    constexpr float kFactor = 0.95f, kScale = 0.9f, kInterval = 5.0f;
    OpponentPace pace(road_pace, tuning(kFactor, kReach, kInterval), 0, 7);
    pace.set_scale(kScale);
    int lowest = 99, highest = -99, changes = 0;
    float before = 0, since = 0, shortest = 1e9f;
    for (int step = 0; step < 60 * 600; ++step) {
        const float node = pace.target_speed({50, 0, 0}, 50, kStep) / (kFactor * kScale);
        const int shift = int(std::lround(node)) - 15;
        lowest = std::min(lowest, shift);
        highest = std::max(highest, shift);
        since += kStep;
        if (step > 0 && !same(node, before)) {
            if (changes++) shortest = std::min(shortest, since);
            since = 0;
        }
        before = node;
    }
    check(lowest == -kReach - 1 && highest == kReach, "skill, scale and a node from -3 to 2 beside the closest one");
    check(changes > 60 && shortest > kInterval - 0.05f, "another node only after 5 s");
}

NFSU_TEST(opponent_pace_pedals) {
    PedalControl p;
    float pedal = 0;
    for (int i = 0; i < 60; ++i) pedal = p.update({40, 30}, kStep);
    check(same(pedal, 1), "10 m/s too slow: full throttle");
    for (int i = 0; i < 60; ++i) pedal = p.update({40, 41.9f}, kStep);
    check(same(pedal, 0), "less than 2 m/s too fast: it rolls and does not brake");
    pedal = p.update({40, 45}, kStep);
    check(pedal < 0 && pedal > -1, "more than that: the brake comes, not at once in full");
    for (int i = 0; i < 60; ++i) pedal = p.update({40, 45}, kStep);
    check(same(pedal, -1), "and grows with every frame");
    check(same(p.update({4, 1}, kStep), 1) && same(p.update({4, 4.5f}, kStep), 0) && same(p.update({4, 6}, kStep), -1),
          "below 5 m/s full pedals or none");
    check(same(p.update({1, 0}, kStep), -1), "below 2 m/s it stops");
}

// Cut of the pedal by the slip of the tyres (0x45e7b0, 0x460100).
NFSU_TEST(opponent_pace_slip_cuts_the_pedal) {
    check(same(slip_for_pedals({5, 4, -3, 6}, 20), 11), "only wheels with more than 4 m/s count");
    check(same(slip_for_pedals({5, 0, 0, 0}, -1), -5), "the other way round when it rolls backwards");

    // One frame after a long time with the same slip: no slope, the integral is slip * 4 frames / 30.
    const auto held = [](PedalInput in) {
        PedalControl p;
        float pedal = 0;
        for (int i = 0; i < 60; ++i) pedal = p.update(in, kStep);
        return pedal;
    };
    const auto cut = [&](float target, float slip) {
        PedalInput in{target, 30, slip};
        in.cut_by_slip = true;
        return held(in);
    };
    constexpr float kIntegral = 0.02f * 4 / 30;
    check(same(held({50, 30, 4.5f}), 1), "in the first 10 s nothing is cut");
    check(same(cut(50, 4.5f), 1 - 4.5f * (0.2f + kIntegral)), "a spinning wheel takes a part of the throttle");
    check(same(cut(50, 12), 0), "two of them all of it");
    check(same(cut(50, -20), 1), "a locked wheel leaves the throttle alone");
    check(same(cut(10, -20), -(1 - 20 * (0.02f + kIntegral))), "and takes a part of the brake");
}

// Track 1001 with the speeds of the file: every opponent wants the speed of a node within its reach.
NFSU_TEST_DATA(opponent_pace_in_a_race) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.catch_up = false;
    setup.opponent_cars = {"GOLF", "MIATA", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    const RacerAiTuning tuning = load_racer_ai_tuning(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const RoadNetwork roads = load_road_network(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    int wrong = 0, checked = 0;
    float slowest = 1e9f, fastest = 0;
    for (int step = 0; step < 60 * 90; ++step) {
        // The driver works with the place before the step.
        std::vector<VehicleState> before;
        std::vector<float> distance;
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            before.push_back(sim.state_of(i));
            distance.push_back(sim.race().route().project(before[i].position).distance);
        }
        sim.update(RaceSimulation::kStep);
        for (size_t i = 1; i < sim.racer_count() && step % 30 == 0; ++i) {
            const SimRacer& r = sim.racer(i);
            const float target = r.ai->target_speed();
            if (target <= 0) continue;                                   // countdown
            if (r.ai->action() == OpponentAction::JustGotHit) continue;  // has a speed of its own
            const RoadPace pace(roads, sim.race().route(), r.vehicle->performance_class());
            const int reach = tuning.node_reach(r.skill) + 1;
            bool found = false;
            for (int shift = -reach; shift < reach; ++shift)
                found = found ||
                        same(target, pace.speed(before[i].position, distance[i], shift) * tuning.speed_factor(r.skill));
            wrong += !found;
            ++checked;
            slowest = std::min(slowest, target);
            fastest = std::max(fastest, target);
        }
    }
    char text[160];
    std::snprintf(text, sizeof(text), "%d target speeds, %d not from a node in reach, %.0f to %.0f m/s", checked, wrong,
                  double(slowest), double(fastest));
    check(checked > 400 && wrong == 0 && slowest < 45 && fastest > 55, text);
}
