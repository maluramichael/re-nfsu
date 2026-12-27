// Jump camera on the real roads (scene/jump_shot, game/road_preview): where it stands, that it sees the car (#3993),
// and two real jumps.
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
#include "game/road_preview.h"
#include "physics/track_collision.h"
#include "scene/camera_jump.h"
#include "scene/jump_shot.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

enum class Way { Forward, Reverse };

struct TrackRoads {
    TrackRoads(const std::string& game_dir, const std::string& id, Way way)
        : file(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + id + ".lzc"))),
          collision(TrackCollision::load(file)),
          roads(load_road_network(file)),
          route(load_track_data(file), way == Way::Reverse),
          track(std::stoi(id)) {}

    RoadAhead ahead() const {
        return [this](Vec3 position, float speed) {
            if (jump_camera_blocked(track, position)) return std::vector<RoadStep>{};
            return road_preview(roads, route, {0, position, speed});
        };
    }
    bool hides(Vec3 car, Vec3 eye) const {
        SegmentHit hit;
        return collision.sweep(car + Vec3{0, 0, 1}, eye, polygon_kind::All, hit);
    }

    ChunkFile file;
    TrackCollision collision;
    RoadNetwork roads;
    Route route;
    int track;
};

// A car in the air above a node of the race road.
ChaseTarget flying_over(const RoadNode& node, const Route& route) {
    ChaseTarget car;
    car.position = node.position + Vec3{0, 0, 2.0f};
    car.forward = node.travel(route.reverse() ? 1 : 0);
    car.velocity = car.forward * 50.0f;
    car.route_distance = route.project(car.position).distance;
    return car;
}

struct Survey {
    int shots = 0, hidden = 0, off_road = 0, refused = 0, too_far = 0;
};

void look(const TrackRoads& t, const ChaseTarget& car, Survey& out) {
    const std::vector<RoadStep> road = t.ahead()(car.position, 50.0f);
    const std::optional<JumpShot> shot = find_jump_shot(road, car, &t.collision);
    if (!shot) {
        ++out.refused;
        return;
    }
    ++out.shots;
    if (t.hides(car.position, shot->takeoff)) ++out.hidden;
    const Vec3 way = shot->takeoff - car.position;
    const float distance = std::sqrt(dot(way, way));
    if (distance < 30.0f || distance > 100.0f) ++out.too_far;
    const auto inside = [&](Vec3 eye) {
        return std::any_of(road.begin(), road.end(), [&](const RoadStep& s) {
            const Vec3 d = eye - s.node;
            const float along = d.x * s.travel.x + d.y * s.travel.y, across = dot(d, s.across());
            return std::fabs(along) < 0.1f && across > s.left && across < s.right;
        });
    };
    if (!inside(shot->takeoff) || !inside(shot->landing)) ++out.off_road;
}

}  // namespace

NFSU_TEST_DATA(camera_jump_sight) {
    for (const char* id : {"1001", "1002"}) {
        const TrackRoads t(game_dir, id, Way::Forward);
        Survey seen;
        for (const RoadSection& s : t.roads.sections) {
            if (!s.racing_line[0]) continue;
            for (size_t i = 0; i < s.nodes.size(); i += 5) look(t, flying_over(s.nodes[i], t.route), seen);
        }
        std::printf("     %s: %d places, car hidden at %d, no camera at %d\n", id, seen.shots, seen.hidden,
                    seen.refused);
        check(seen.shots > 100 && seen.off_road == 0, "eyes stand on the road, 2 m inside its edge");
        check(seen.too_far == 0, "between 30 and 100 m from the car");
        // The original looks at the road only: in bends a wall hides the car. The own rule then keeps the chase camera.
        check(seen.hidden * 5 < seen.shots, "the way along the road is free nearly everywhere");
    }
}

// Two jumps at which the camera lost the car (state at the take-off from the autopilot with the super car). The car
// flies its parabola; as long as the camera runs it has to see it.
namespace {

struct Seen {
    int shown = 0, landing = 0, hidden = 0, steep = 0;
};

Seen fly(const TrackRoads& t, Vec3 position, Vec3 velocity) {
    JumpCamera camera;
    camera.set_road(t.ahead());
    Seen seen;
    for (int frame = 0; frame < 600; ++frame) {
        const float flown = static_cast<float>(frame) / 60.0f;  // s
        ChaseTarget car;
        car.position = position + velocity * flown;
        car.position.z -= 4.9f * flown * flown;
        car.velocity = velocity;
        car.velocity.z -= 9.8f * flown;
        car.forward = car.velocity * (1.0f / std::sqrt(dot(car.velocity, car.velocity)));
        car.wheels_on_ground = 0;
        car.route_distance = t.route.project(car.position).distance;
        GroundHit ground;
        if (car.velocity.z < 0 && t.collision.query(car.position, ground) && car.position.z - ground.height < 0.3f)
            break;
        camera.update(car, 1.0f / 60, &t.collision, &t.collision);
        if (!camera.active()) continue;
        ++seen.shown;
        if (camera.mode() == JumpCamera::Landing) ++seen.landing;
        const Vec3 d = car.position - camera.view().eye;
        if (t.hides(car.position, camera.view().eye)) ++seen.hidden;
        if (d.z > 0 && d.z * d.z > d.x * d.x + d.y * d.y) ++seen.steep;
    }
    return seen;
}

}  // namespace

NFSU_TEST_DATA(camera_jump_flights) {
    const Seen seen = fly({game_dir, "1006", Way::Reverse}, {630, -193, 46.4f}, {-8, 56, 17});
    std::printf("     1006: %d frames, landing %d, hidden %d, steep %d\n", seen.shown, seen.landing, seen.hidden,
                seen.steep);
    check(seen.shown > 30 && seen.landing > 0 && seen.hidden == 0 && seen.steep == 0, "the camera shows the jump");
    const TrackRoads bridge(game_dir, "1002", Way::Forward);
    const Vec3 place = {1285, -908, 50.5f};
    check(bridge.ahead()(place, 72).empty() && !road_preview(bridge.roads, bridge.route, {0, place, 72}).empty(),
          "1002: no camera at the jump the original leaves out (0x42c4b0)");
}
