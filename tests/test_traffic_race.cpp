// Ganze Rennen mit Verkehr: Die eigenen Gegner weichen aus oder bremsen und kommen ins Ziel.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "fpu24.h"
#include "game/ai_driver.h"
#include "game/race_simulation.h"
#include "game/route.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct Result {
    int cars = 0, finished = 0, resets = 0, traffic_hits = 0;
    double time = 0, mean_finish = 0;
};

Result run(const std::string& game_dir, int track, int level, uint32_t seed) {
    RaceSetup setup;
    setup.track_id = track;
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.traffic_level = level;
    setup.seed = seed;
    RaceSimulation sim(game_dir, setup);
    Result r;
    r.cars = int(sim.racer_count());
    const float dt = RaceSimulation::kStep;
    while (r.time < 600 && sim.race().state() != RaceState::Finished) {
        sim.update(dt);
        r.time += dt;
        for (const RaceEvent& e : sim.take_events()) {
            if (e.type == RaceEventType::Finished) ++r.finished, r.mean_finish += e.time;
            if (e.type == RaceEventType::Reset) ++r.resets;
        }
    }
    if (r.finished) r.mean_finish /= r.finished;
    r.traffic_hits = sim.traffic() ? sim.traffic()->hits() : 0;
    return r;
}

struct Crossings {
    bool allowed = false;  // the track has a spawn point for this level and direction
    int seen = 0;
};

// Cars of the spawn points (chunk 0x34124, CrossTrafficEmitter of the original) that drive across the race road.
Crossings crossings(const std::string& game_dir, int track, int level, uint32_t seed) {
    RaceSetup setup;
    setup.track_id = track;
    setup.laps = 1;
    setup.mode = DriveMode::Drag;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.traffic_level = level;
    setup.seed = seed;
    RaceSimulation sim(game_dir, setup);
    const Traffic& traffic = *sim.traffic();
    const Route& route = sim.race().route();
    Crossings out;
    for (const TrafficSpawnPoint& p : traffic.network().spawn_points)
        out.allowed = out.allowed || p.usable(level, 0, 0) || p.usable(level, 0, 1);
    std::vector<float> before(traffic.size(), 0.0f);  // m beside the route, 0 = not a crossing car
    for (int i = 0; i < 60 * 60 && !sim.race().racer(0).finished; ++i) {
        sim.update(RaceSimulation::kStep);
        for (size_t k = 0; k < traffic.size(); ++k) {
            const TrafficCar& car = traffic.car(k);
            const RouteSample s = route.project(car.vehicle->position());
            const bool across = std::fabs(dot(car.vehicle->forward(), lateral_axis(s.tangent))) > 0.7f;
            const float now = traffic.visible(k) && car.spawn_point >= 0 && across ? s.lateral : 0.0f;
            out.seen += before[k] * now < 0;
            before[k] = now;
        }
    }
    return out;
}

// Most traffic cars that got a new place within one second. The street rules move one car per second at most
// (0x6b5a30), the drag rules up to 22 every 0.3 s.
int most_moves_in_a_second(const std::string& game_dir, const RaceSetup& setup) {
    constexpr int kStepsPerSecond = 60, kSeconds = 60;
    RaceSimulation sim(game_dir, setup);
    std::vector<int> moved = {sim.traffic()->teleports()};  // after each step
    int most = 0;
    for (int step = 1; step <= kSeconds * kStepsPerSecond; ++step) {
        sim.update(RaceSimulation::kStep);
        moved.push_back(sim.traffic()->teleports());
        // One step less than a second: two moves exactly one second apart do not count together.
        const int before = step >= kStepsPerSecond ? moved[size_t(step - kStepsPerSecond + 1)] : moved.front();
        most = (std::max)(most, moved.back() - before);
    }
    return most;
}

}  // namespace

// 0x421a50 asks "is this a drag race": every other race places its traffic by the street rules.
NFSU_TEST_DATA(traffic_rules_per_race) {
    const Fpu24 fpu;
    struct Case {
        const char* name;
        int track;
        DriveMode mode;
        bool knockout, career;
    };
    for (const Case& c :
         {Case{"circuit", 1001, DriveMode::Street, false, false},
          Case{"career circuit", 1001, DriveMode::Street, false, true},
          Case{"sprint", 1102, DriveMode::Street, false, false}, Case{"knockout", 1001, DriveMode::Street, true, false},
          Case{"drag", 1201, DriveMode::Drag, false, false}}) {
        RaceSetup setup;
        setup.track_id = c.track;
        setup.laps = 4;
        setup.mode = c.mode;
        setup.knockout = c.knockout;
        setup.career = c.career;
        setup.autodrive = true;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        setup.traffic_level = 3;
        const int most = most_moves_in_a_second(game_dir, setup);
        const bool drag = c.mode == DriveMode::Drag;
        check(drag ? most > 1 : most == 1, std::string(c.name) + ": " + (drag ? "drag" : "street") + " rules, " +
                                               std::to_string(most) + " cars moved within a second");
    }
}

// Dragrennen mit Verkehr: Die Gegner wählen Spuren an den Autos vorbei.
NFSU_TEST_DATA(traffic_drag_race) {
    const Fpu24 fpu;
    int home = 0, total = 0, crashed = 0, cars = 0;
    for (const int track : {1201, 1202, 1206, 1207, 1210, 1214})
        for (const uint32_t seed : {1u, 2u}) {
            RaceSetup setup;
            setup.track_id = track;
            setup.laps = 1;
            setup.mode = DriveMode::Drag;
            setup.autodrive = true;
            setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
            setup.traffic_level = 1;
            setup.seed = seed;
            RaceSimulation sim(game_dir, setup);
            cars += int(sim.traffic()->size());
            for (int i = 0; i < 60 * 90 && sim.race().state() != RaceState::Finished; ++i)
                sim.update(RaceSimulation::kStep);
            int here = 0, out = 0;
            for (size_t i = 0; i < sim.racer_count(); ++i) {
                const RacerStatus& r = sim.race().racer(i);
                here += r.finished && !r.retired;
                out += r.retired != 0;
            }
            std::printf("     %d Startwert %u: %d im Ziel, %d ausgeschieden, %d Verkehrsautos getroffen\n", track,
                        unsigned(seed), here, out, sim.traffic()->hits());
            home += here;
            crashed += out;
            total += 4;
        }
    check(cars > 0 && home + crashed == total, "Drag mit Verkehr: kein Auto bleibt hängen");
    check(home * 10 >= total * 9, "Drag mit Verkehr: mindestens neun von zehn im Ziel (" + std::to_string(home) +
                                      " von " + std::to_string(total) + ")");
}

// 1202 has no spawn points and 1210 allows none of its eight in race direction.
NFSU_TEST_DATA(traffic_drag_crossing) {
    const Fpu24 fpu;
    constexpr int kLevel = 3;
    int tracks_with = 0;
    for (const int track : {1201, 1202, 1206, 1207, 1210, 1214}) {
        const Crossings c = crossings(game_dir, track, kLevel, 1);
        tracks_with += c.allowed;
        check(c.allowed == (c.seen > 0), std::to_string(track) + ": " + std::to_string(c.seen) +
                                             " cars crossed the road, spawn points " + (c.allowed ? "yes" : "no"));
    }
    check(tracks_with == 4, "crossing traffic on 1201, 1206, 1207 and 1214");
}

NFSU_TEST_DATA(traffic_race_sim) {
    const Fpu24 fpu;
    for (const int track : {1001, 1102}) {
        const Result free = run(game_dir, track, 0, 1);
        int finished = 0, cars = 0, resets = 0, hits = 0;
        double time = 0;
        for (const uint32_t seed : {1u, 2u, 3u}) {
            const Result r = run(game_dir, track, 2, seed);
            std::printf(
                "     %d Startwert %u: %d von %d im Ziel, %d Rücksetzungen, %d Verkehrsautos getroffen, "
                "im Schnitt %.1f s\n",
                track, unsigned(seed), r.finished, r.cars, r.resets, r.traffic_hits, r.mean_finish);
            finished += r.finished;
            cars += r.cars;
            resets += r.resets;
            hits += r.traffic_hits;
            time += r.mean_finish / 3;
        }
        std::printf("     %d ohne Verkehr: %d Rücksetzungen, im Schnitt %.1f s\n", track, free.resets,
                    free.mean_finish);
        const std::string id = std::to_string(track);
        check(finished == cars,
              id + " Stufe 2: alle " + std::to_string(cars) + " Autos im Ziel (" + std::to_string(finished) + ")");
        check(resets <= 3 * free.resets + 9, id + ": höchstens drei Rücksetzungen mehr je Rennen (" +
                                                 std::to_string(resets) + " gegen 3 x " + std::to_string(free.resets) +
                                                 ")");
        check(hits <= 18, id + ": die Gegner treffen den Verkehr selten (" + std::to_string(hits) + " Autos)");
        check(time < free.mean_finish * 1.15, id + ": höchstens 15 % langsamer");
    }
}
