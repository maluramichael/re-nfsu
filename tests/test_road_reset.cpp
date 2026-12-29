// Resets onto the road network (engine/game/road_reset.h, Race::reset_pose): a car stays on its level where the track
// runs over itself.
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
