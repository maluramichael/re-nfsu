// Opponents: car rating (physics/ride_rating.h), Block action by aggression class (game/ai_driver.h) and the
// skills of the safety races (Speed.exe 1.4: 0x4b4040, 0x450ec0, 0x5a1b10; docs/race/karriere.md).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/ai_driver.h"
#include "game/career.h"
#include "game/career_race.h"
#include "game/route.h"
#include "physics/ride_rating.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

ChunkFile frontb(const std::string& game_dir) {
    return ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
}

std::string text(const char* format, double a, double b = 0, double c = 0) {
    char out[200];
    std::snprintf(out, sizeof(out), format, a, b, c);
    return out;
}

// Straight open road along +x, 2000 m.
TrackData straight_road() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.first_node = 0;
    p.end_node = 21;
    p.spline_points = 21;
    p.length = 2000.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 20; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = 100.0f * float(i);
        d.nodes.push_back(n);
    }
    return d;
}

// Within 40 points (the tolerance after three rounds), or out of parts to add or remove.
bool close_or_at_limit(const CarInfo& car, const UpgradeSpec& spec, float target) {
    const float value = ride_rating(car, spec).value;
    if (std::fabs(value - target) <= 40.0f) return true;
    for (const size_t path : {0u, 2u, 3u, 5u})
        if (spec.level[path] != (value < target ? 3 : 0)) {
            std::printf("     %s: %.0f points, target %.0f\n", car.name.c_str(), value, target);
            return false;
        }
    return true;
}

struct Chase {
    int aggression = 1;
    bool human = true;
    float gap = 15.0f;     // m between the centres
    float closing = 2.0f;  // m/s
    bool traffic = false;  // a parked car ahead on the lane of the chaser
    float wait = 13.0f;    // s since the start
};

// The opponent holds 30 m/s on the middle of the road for two seconds, the chaser stays 3 m to the side of it.
float covered(const Route& route, const Chase& c, bool* blocking = nullptr) {
    AiSettings s;
    s.aggression = c.aggression;
    AiDriver driver(route, s);
    const bool racing = true;
    std::vector<RoadRacer> cars(2);
    std::vector<RoadObstacle> parked;
    driver.set_rivals(&cars, 0);
    if (c.traffic) driver.set_obstacles(&parked);
    VehicleState me;
    me.forward = {1, 0, 0};
    me.position = {100, 0, 0};
    driver.update(me, c.wait, racing);
    me.velocity = {30, 0, 0};
    for (int step = 0; step < 120; ++step) {
        me.position.x += 0.5f;
        const RouteSample here = route.project(me.position);
        cars[0] = {here.distance, here.lateral, 30, 30, 2.3f, 0, false};
        cars[1] = {here.distance - c.gap, 3.0f, 30 + c.closing, 30 + c.closing, 2.3f, 0, c.human};
        parked.assign(1, RoadObstacle{here.distance + 35.0f, 3.0f});
        driver.update(me, 1.0f / 60.0f, racing);
    }
    if (blocking) *blocking = driver.blocking();
    return driver.evade_offset();
}

struct OpenEvents {
    uint32_t first = 0;
    bool only_tournaments = true;
};
OpenEvents open_events(const Career& c) {
    OpenEvents open;
    for (uint32_t id = 1; id < 114; ++id) {
        if (c.status(id) != EventStatus::Open) continue;
        if (!open.first) open.first = id;
        if (c.event(id)->kind != 1) open.only_tournaments = false;
    }
    return open;
}

// The safety race a player without money gets here, as a copy: empty when parts are not what is missing.
std::optional<CareerEvent> safety_race_when_broke(Career broke) {
    if (broke.all_unlocked_upgrades_bought()) return std::nullopt;
    broke.spend(int(broke.cash()));
    broke.refresh_open_events();
    for (uint32_t id = 120; id <= 122; ++id)
        if (broke.status(id) == EventStatus::Open) return *broke.event(id);
    return std::nullopt;
}

// The middle opponent on easy and hard and the last one on hard tell the bands apart.
bool skills_of_band(const CareerEvent& safety, int band) {
    const int want[3][3] = {{1, 4, 4}, {2, 4, 4}, {3, 5, 6}};
    const std::vector<CareerOpponent>& op = safety.opponents;
    return op.size() == 3 && op[1].skill[0] == want[band][0] && op[1].skill[2] == want[band][1] &&
           op[2].skill[2] == want[band][2];
}

}  // namespace

NFSU_TEST(opponent_block_by_aggression) {
    const TrackData road = straight_road();
    const bool backwards = false;
    const Route route(road, backwards);
    auto lane = [&](Chase c) { return covered(route, c); };
    auto is = [](float a, float b) { return std::fabs(a - b) < 0.01f; };

    check(is(lane({}), 3.0f), "class 1 covers the lane of the player behind");
    check(is(lane({-1}), 0.0f), "without a class nobody blocks");
    Chase c;
    c.wait = 5.0f;
    check(is(lane(c), 0.0f), "not in the first 12 s of the race");

    c = {};
    c.closing = 0.0f;
    check(is(lane(c), 3.0f), "the player is blocked within 35 m without closing in");
    c.gap = 40.0f;
    check(is(lane(c), 0.0f), "but not at 40 m");
    c.gap = 15.0f;
    c.closing = -6.0f;
    check(is(lane(c), 0.0f), "and not while falling back by 6 m/s");

    c = {};
    c.human = false;
    check(is(lane(c), 0.0f), "another opponent that needs 10 s to get alongside is ignored");
    c.closing = 12.0f;
    check(is(lane(c), 3.0f), "one that needs less than 2 s is blocked");

    c = {};
    c.traffic = true;
    bool blocking = true;
    const float careful = covered(route, c, &blocking);
    check(!blocking && careful < 0.5f, text("class 1 leaves the lane to the traffic: %.2f m", careful));
    c.aggression = 0;
    check(is(lane(c), careful), "class 0 does the same");
    c.aggression = 2;
    const float stubborn = covered(route, c, &blocking);
    check(blocking && is(stubborn, 3.0f), text("class 2 keeps blocking: %.2f m", stubborn));
}

NFSU_TEST_DATA(career_opponent_ratings) {
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const ChunkFile file = frontb(game_dir);
    const std::vector<CareerEvent> events = load_career_events(file);
    const std::vector<CarPreset> presets = load_car_presets(file);
    check(std::fabs(fixed_rating_target(7) - 581.7f) < 0.01f && std::fabs(fixed_rating_target(9) - 707.9f) < 0.01f,
          "targets of the ratings 7 and 9: 581.7 and 707.9 points");

    // Fixed ratings: ten rows, the car comes out the same whatever the player drives.
    int fixed = 0;
    bool same = true;
    bool reached = true;
    for (const CareerEvent& e : events)
        for (const CareerOpponent& op : e.opponents) {
            if (op.rating < 0) continue;
            ++fixed;
            const CarInfo& car = find_car_info(infos, find_car_preset(presets, op.preset_hash)->car);
            const UpgradeSpec spec = match_fixed_rating(car, op.rating, 3);
            const float value = ride_rating(car, spec).value;
            reached = reached && close_or_at_limit(car, spec, fixed_rating_target(op.rating));
            same = same && spec.level[4] == 3 && match_fixed_rating(car, op.rating, 1).level[4] == 1;
            std::printf("     event %u %s %s: rating %d, target %.0f, car %.0f of at most %.0f\n", e.id,
                        op.name.c_str(), car.name.c_str(), op.rating, fixed_rating_target(op.rating), value,
                        ride_rating(car, UpgradeSpec::all(3)).value);
        }
    check(fixed == 10, "ten opponent rows with a fixed rating: " + std::to_string(fixed));
    check(same, "nitrous level from the player");
    check(reached, "each reaches its target, or it has all parts and still is too slow");
}

// Rating -1: every tuner car follows the player's rating.
NFSU_TEST_DATA(career_opponents_match_the_player) {
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    float off = 0, before = 0;
    int cars = 0;
    bool follows = true;
    for (const char* mine : {"MIATA", "GOLF", "SKYLINE"})
        for (int level = 0; level <= 4; ++level) {  // 4: all parts and the unique ones on top
            UpgradeSpec player = UpgradeSpec::all(std::min(level, 3));
            if (level == 4) player.junkman.fill(true);
            const float target = ride_rating(find_car_info(infos, mine), player).value;
            for (const CarInfo& car : infos) {
                if (!car.tuner) continue;
                const UpgradeSpec spec = match_player_rating(car, player, target);
                follows = follows && close_or_at_limit(car, spec, target);
                off += std::fabs(ride_rating(car, spec).value - target);
                before += std::fabs(ride_rating(car, player).value - target);
                ++cars;
            }
        }
    off /= float(cars);
    before /= float(cars);
    check(follows, "each car reaches the player's rating, or it has no or all parts");
    check(off < before, text("mean distance to the player %.1f points, with the same levels %.1f", off, before));
}

// The race uses it: event 113 (rating 9) and event 1 (rating -1).
NFSU_TEST_DATA(career_race_tunes_opponents) {
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const ChunkFile file = frontb(game_dir);
    const std::vector<CareerEvent> events = load_career_events(file);
    const std::vector<CarPreset> presets = load_car_presets(file);
    for (const uint32_t id : {113u, 1u}) {
        const CareerEvent& e = *find_career_event(events, id);
        const CareerRun run(e, 1, career_entrants(e, "GOLF", presets));
        const RaceSetup setup = career_race_setup(run, {});
        const RaceSimulation sim(game_dir, setup);
        const Vehicle& me = *sim.racer(0).vehicle;
        const SimRacer& other = sim.racer(1);
        const float target = id == 113 ? fixed_rating_target(9) : me.performance_measure();
        const float stock = ride_rating(find_car_info(infos, other.car), {}).value;
        const float value = other.vehicle->performance_measure();
        check(std::fabs(value - target) <= std::fabs(stock - target) &&
                  (id == 113 || other.vehicle->performance_class() == me.performance_class()),
              "event " + std::to_string(id) +
                  text(": opponent %.0f points, target %.0f, stock %.0f", value, target, stock));
    }
}

// A quick race has no entries per opponent: all of them follow the player's rating (0x4b4380).
NFSU_TEST_DATA(quick_race_tunes_opponents) {
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    for (const int level : {0, 2}) {
        RaceSetup setup;
        setup.player_car = "SKYLINE";
        setup.opponent_cars = {"GOLF", "CIVIC", "LANCER"};
        setup.tune = level;
        const bool own_laps = true;
        apply_quick_race_options({}, own_laps, setup);
        const RaceSimulation sim(game_dir, setup);
        const Vehicle& me = *sim.racer(0).vehicle;
        for (size_t k = 1; k < sim.racer_count(); ++k) {
            const SimRacer& other = sim.racer(k);
            const UpgradeSpec want =
                match_player_rating(find_car_info(infos, other.car), UpgradeSpec::all(level), me.performance_measure());
            check(other.upgrades.level == want.level && other.upgrades.junkman == want.junkman &&
                      other.vehicle->performance_class() == me.performance_class(),
                  other.car + text(": %.0f points, player %.0f with level %.0f", other.vehicle->performance_measure(),
                                   me.performance_measure(), level));
        }
    }
}

// The same race once as it comes from the menu and once with blocking off.
NFSU_TEST_DATA(quick_race_opponents_block) {
    auto blocked_steps = [&](const std::vector<int>& aggression) {
        RaceSetup setup;
        setup.track_id = 1001;
        setup.laps = 1;
        setup.autodrive = true;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        setup.opponent_aggression = aggression;
        RaceSimulation sim(game_dir, setup);
        int blocked = 0;
        for (int step = 0; step < 60 * 60; ++step) {
            sim.update(RaceSimulation::kStep);
            for (size_t k = 1; k < sim.racer_count(); ++k) blocked += sim.racer(k).ai->blocking();
        }
        return blocked;
    };
    const int usual = blocked_steps({});
    check(usual > 0, "opponents cover the lane of a car behind, steps in the first minute: " + std::to_string(usual));
    check(usual == blocked_steps({1, 1, 1}), "with aggression class 1");
    check(blocked_steps({-1, -1, -1}) == 0, "and never without a class");
}

NFSU_TEST_DATA(career_safety_race_skills) {
    const ChunkFile file = frontb(game_dir);
    Career c(load_career_events(file), load_upgrade_prices(file));
    c.new_game("MIATA", 1, 9500);
    // Win everything in order. Whenever only tournaments are left, look at the race that opens for a broke player.
    int seen[3] = {};
    bool right = true;
    for (int turn = 0; turn < 200 && !c.finished(); ++turn) {
        c.refresh_open_events();
        const OpenEvents open = open_events(c);
        if (!open.first) break;
        const std::optional<CareerEvent> safety = open.only_tournaments ? safety_race_when_broke(c) : std::nullopt;
        if (safety) {
            const int band = open.first < 50 ? 0 : open.first < 78 ? 1 : 2;
            ++seen[band];
            right = right && skills_of_band(*safety, band);
        }
        c.start_event(open.first);
        c.win_event(open.first, 1);
    }
    check(right && seen[0] > 0 && seen[1] > 0 && seen[2] > 0,
          text("safety race skills by progress, seen %.0f, %.0f, %.0f times", seen[0], seen[1], seen[2]));
}
