// Tracks that cross over themselves (1306, 1308): the route is flat, so where two levels lie on top of each other only
// the place before tells which one a car is on.
#include <algorithm>
#include <cmath>
#include <string>

#include "assets/track_data.h"
#include "check.h"
#include "fpu24.h"
#include "game/race_simulation.h"
#include "game/route.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kNodeGap = 10.0f;

// 200 m east, 100 m north, 100 m west and 200 m south: the last leg crosses the first one at (100, 0).
Route crossing_route() {
    TrackData data;
    Vec3 at;
    auto leg = [&](Vec3 way, int nodes) {
        for (int i = 0; i < nodes; ++i) {
            RouteNode n;
            n.x = at.x;
            n.y = at.y;
            n.distance = float(data.nodes.size()) * kNodeGap;
            data.nodes.push_back(n);
            at = at + way * kNodeGap;
        }
    };
    leg({1, 0, 0}, 20);
    leg({0, 1, 0}, 10);
    leg({-1, 0, 0}, 10);
    leg({0, -1, 0}, 21);
    RoutePath path;
    path.closed = false;
    path.first_node = 0;
    path.end_node = int16_t(data.nodes.size());
    path.length = float(data.nodes.size() - 1) * kNodeGap;
    data.paths.push_back(path);
    const bool reverse = false;
    return Route(data, reverse);
}

}  // namespace

NFSU_TEST(route_cursor_keeps_its_level) {
    const Route route = crossing_route();
    const RouteSample before = route.project({80, 3, 0});
    check(std::fabs(before.distance - 80) < 0.1f, "starts on the lower level");
    // 3 m beside the middle of the lower road, 1 m beside that of the upper one.
    const Vec3 below_bridge{99, 3, 0};
    check(route.project(below_bridge).distance > 400, "a global search finds the upper level");
    RouteCursor cursor(before, {80, 3, 0});
    check(std::fabs(cursor.update(route, below_bridge).distance - 99) < 0.1f, "the cursor stays on the lower level");
}

// Under the bridge of 1308 the driver took the road above for his own, turned into the wall and drove back for more
// than a fifth of the lap. Getting stuck in a bend costs him 0.05 laps.
NFSU_TEST_DATA(drift_pilot_two_levels) {
    constexpr float kMostLapsBack = 0.1f;
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1308;
    setup.laps = 1;
    setup.mode = DriveMode::Drift;
    setup.over_car = autopilot_car(setup.mode);
    const bool drag = false;
    for (int attempt = 0; attempt < 3; ++attempt) {
        RaceSimulation sim(game_dir, setup);
        float furthest = 0, back = 0;
        test::drive_with_pilot(sim, drag, 120, attempt, [&](const RaceSimulation& race) {
            const float progress = race.race().racer(0).progress;
            furthest = std::max(furthest, progress);
            back = std::max(back, furthest - progress);
        });
        check(sim.race().racer(0).finished && back < kMostLapsBack, "way of driving " + std::to_string(attempt + 1) +
                                                                        " finishes the lap, at most " +
                                                                        std::to_string(back) + " laps back");
    }
}
