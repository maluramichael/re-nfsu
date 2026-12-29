// Resets onto the road network (engine/game/road_reset.h, Race::reset_pose): a car stays on its level where the track
// runs over itself, and it rolls on along the route.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/road_network.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/ai_driver.h"
#include "game/ai_line.h"
#include "game/race.h"
#include "game/race_simulation.h"
#include "game/road_reset.h"
#include "physics/track_collision.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kFrame = 1.0f / 30.0f;  // s
constexpr float kStride = 5.0f;         // m between two places of the car

enum class Way { Forward, Reverse };

RaceConfig config(Way way) {
    RaceConfig c;
    c.laps = 4;
    c.reverse = way == Way::Reverse;
    return c;
}

struct Course {
    Course(const std::string& game_dir, const std::string& id, Way way)
        : file(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + id + ".lzc"))),
          track(load_track_data(file)),
          collision(TrackCollision::load(file)),
          roads(load_road_network(file)),
          race(track, config(way), &collision),
          line(race.route(), AiSettings{}, &track) {
        race.set_roads(&roads);
        constexpr bool kHuman = true;
        race.add_racer("player", kHuman);
        const Vec3 grid = race.grid(1).front().position;
        from = race.route().project(grid).distance;
        line.follow_line(build_ai_corridor(race.route(), collision, track.zones, grid, from), from,
                         ai_ground_probe(collision));
        race.start();
        while (race.state() != RaceState::Running) drive(0);
    }

    // The car on the driving line, metres after the start. The line knows the levels, not the road network.
    void drive(float metres) {
        StartPose p;
        line.line_pose(from + metres, p.position, p.heading);
        put(p);
    }
    void put(const StartPose& p) {
        car.position = p.position;
        car.forward = {std::cos(p.heading), std::sin(p.heading), 0};
        race.update(kFrame, {car});
    }

    ChunkFile file;
    TrackData track;
    TrackCollision collision;
    RoadNetwork roads;
    Race race;
    AiDriver line;
    VehicleState car;
    float from = 0;  // m along the route
};

float flat_distance(Vec3 a, Vec3 b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

}  // namespace

// Track 1308 at the place where the drift driver was thrown from the lower road (z -13.5) onto the upper one (0.3).
NFSU_TEST_DATA(road_reset_keeps_level_1308) {
    Course c(game_dir, "1308", Way::Forward);
    const Vec3 stuck{-60.0f, -1287.0f, -13.5f};
    float driven = 0;
    const auto there = [&] {
        return flat_distance(c.car.position, stuck) < 35.0f && std::fabs(c.car.position.z - stuck.z) < 3.0f;
    };
    while (!there() && driven < c.race.route().length()) c.drive(driven += kStride);
    check(there(), "the lap passes the place");
    c.car.position = stuck;
    c.race.update(kFrame, {c.car});
    const float before = c.race.racer(0).progress;
    c.race.take_events();
    c.race.request_reset(0, c.car);
    const std::vector<RaceEvent> events = c.race.take_events();
    check(events.size() == 1 && events[0].type == RaceEventType::Reset, "one reset");
    if (events.empty()) return;
    const Vec3 to = events[0].pose.position;
    c.put(events[0].pose);
    const float after = c.race.racer(0).progress;
    std::printf("     (%.1f %.1f %.1f), progress %.3f -> %.3f\n", to.x, to.y, to.z, before, after);
    check(before > 0.2f && std::fabs(to.z - stuck.z) < 2.0f, "the car stays on the lower road");
    check(std::fabs(after - before) < 0.05f, "and keeps its progress");
}

NFSU_TEST_DATA(road_reset_keeps_level_drift_tracks) {
    for (const char* id : {"1301", "1302", "1303", "1304", "1305", "1306", "1307", "1308"}) {
        for (const Way way : {Way::Forward, Way::Reverse}) {
            Course c(game_dir, id, way);
            int wrong_level = 0;
            float farthest = 0;
            const int stops = static_cast<int>(c.race.route().length() / kStride);
            for (int i = 0; i <= stops; ++i) {
                c.drive(static_cast<float>(i) * kStride);
                const Vec3 to = c.race.reset_pose({c.car.position, c.race.racer(0).sample.distance}).position;
                if (std::fabs(to.z - c.car.position.z) > 4.0f) ++wrong_level;
                farthest = std::max(farthest, flat_distance(to, c.car.position));
            }
            char text[128];
            std::snprintf(text, sizeof text, "%s%s: %d places, %d on the wrong level, farthest %.1f m", id,
                          way == Way::Reverse ? " reverse" : "", stops + 1, wrong_level, farthest);
            check(wrong_level == 0 && farthest < 40.0f, text);
        }
    }
}

NFSU_TEST(road_reset_speed) {
    const Vec3 route{0, 1, 0};
    const auto speed = [&](Vec3 forward, Vec3 velocity) {
        VehicleState car;
        car.forward = forward;
        car.velocity = velocity;
        return reset_speed(car, route);
    };
    const Vec3 along{0, 1, 0}, against{0, -1, 0}, aslant{0.8f, 0.6f, 0};
    check(speed(along, along * 30.0f) == kMostResetSpeed, "fast along the route: the most it can be");
    check(std::fabs(speed(along, along * 5.0f) - 5.0f) < 1e-4f, "slow along the route: its own speed");
    check(std::fabs(speed(aslant, aslant * 10.0f) - 6.0f) < 1e-4f, "aslant: the part along the route");
    check(speed(against, against * 30.0f) == 0, "against the route: stands");
    check(speed(along, along * -10.0f) == 0, "backwards: stands");
}

namespace {

struct Rolling {
    bool reset = false;
    float speed = 0;   // m/s right after the reset
    float wheels = 0;  // m/s
    float later = 0;   // m/s, half a second later without throttle
};

// The player drives at 30 m/s, turned by `turn` (rad) against the route, and asks for a reset.
Rolling reset_at_speed(const std::string& game_dir, Way way, float turn) {
    constexpr float kFast = 30.0f;  // m/s
    constexpr bool kInGear = true;
    RaceSetup setup;
    setup.track_id = 1001;
    setup.reverse = way == Way::Reverse;
    RaceSimulation sim(game_dir, setup);
    while (sim.race().state() != RaceState::Running) sim.update(RaceSimulation::kStep);
    Vehicle& car = *sim.racer(0).vehicle;
    const Vec3 route = sim.race().racer(0).sample.tangent;
    car.glide(car.position(), std::atan2(route.y, route.x) + turn, kFast, kInGear);
    sim.take_events();
    sim.request_player_reset(0);
    sim.update(RaceSimulation::kStep);
    const std::vector<RaceEvent> events = sim.take_events();
    Rolling r;
    r.reset =
        std::any_of(events.begin(), events.end(), [](const RaceEvent& e) { return e.type == RaceEventType::Reset; });
    r.speed = car.forward_speed();
    r.wheels = car.wheel(2).spin_rate * car.info().wheels[2].radius;
    for (int i = 0; i < 30; ++i) sim.update(RaceSimulation::kStep);
    r.later = car.forward_speed();
    return r;
}

std::string describe(Way way, const char* direction, const Rolling& r) {
    char text[160];
    std::snprintf(text, sizeof text, "%s%s: %.2f m/s, wheels %.2f m/s, half a second later %.2f m/s",
                  way == Way::Reverse ? "reverse, " : "", direction, r.speed, r.wheels, r.later);
    return text;
}

}  // namespace

NFSU_TEST_DATA(road_reset_rolls_on) {
    constexpr float kHalfTurn = 3.14159265f;
    for (const Way way : {Way::Forward, Way::Reverse}) {
        const Rolling along = reset_at_speed(game_dir, way, 0);
        // Without throttle the engine brakes the car as soon as the first gear is in.
        check(along.reset && std::fabs(along.speed - kMostResetSpeed) < 0.2f &&
                  std::fabs(along.wheels - kMostResetSpeed) < 0.2f && along.later > kMostResetSpeed / 2 &&
                  along.later < kMostResetSpeed,
              describe(way, "along the route", along));
        const Rolling against = reset_at_speed(game_dir, way, kHalfTurn);
        check(against.reset && std::fabs(against.speed) < 0.1f && std::fabs(against.wheels) < 0.1f &&
                  std::fabs(against.later) < 0.1f,
              describe(way, "against the route", against));
    }
}

// The opponents drive with the simple physics, the change to it comes in the step after the reset.
NFSU_TEST_DATA(road_reset_rolls_on_simple_physics) {
    RaceSetup setup;
    setup.track_id = 1001;
    const RaceSimulation sim(game_dir, setup);
    Vehicle& car = *sim.racer(0).vehicle;
    car.reset(car.position(), car.heading(), kMostResetSpeed);
    car.set_mover(Mover::Mellow);
    car.step(VehicleControls{}, RaceSimulation::kStep);
    const float first = car.forward_speed();
    for (int i = 0; i < 30; ++i) car.step(VehicleControls{}, RaceSimulation::kStep);
    char text[96];
    std::snprintf(text, sizeof text, "%.2f m/s, half a second later %.2f m/s", first, car.forward_speed());
    check(std::fabs(first - kMostResetSpeed) < 0.5f && car.forward_speed() > kMostResetSpeed / 2, text);
}
