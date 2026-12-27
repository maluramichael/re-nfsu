// The cameras of the drag tracks (assets/drag_camera_keys, scene/drag_camera, docs/module-drag.md).
#include <cmath>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/drag_camera_keys.h"
#include "check.h"
#include "config/game_options.h"
#include "core/file.h"
#include "physics/car_info.h"
#include "scene/chase_camera.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kSpeed = 50.0f;
constexpr float kRouteLength = 2000.0f;

std::vector<DragCameraKey> keys_of(const std::string& game_dir, int track) {
    const std::string file = "Tracks/TRACKB" + std::to_string(track) + ".lzc";
    return load_drag_camera_keys(ChunkFile::load(path_join(game_dir, file)));
}

float distance(Vec3 a, Vec3 b) {
    const Vec3 way = a - b;
    return std::sqrt(dot(way, way));
}

// A car on a straight route along +x: its place is its distance.
ChaseTarget car_at(float distance) {
    ChaseTarget t;
    t.position = {distance, 0, 0};
    t.velocity = {kSpeed, 0, 0};
    t.speed = kSpeed;
    t.surface = 1;  // ROAD
    t.route_distance = distance;
    return t;
}

// Drives a camera from one distance to another, in whole steps that end exactly there.
void drive(ChaseCamera& camera, float from, float to) {
    for (int left = int((to - from) / (kSpeed * kDt)); left >= 0; --left)
        camera.update(car_at(to - float(left) * kSpeed * kDt), kDt);
}

ChaseCamera camera_with(const std::string& game_dir, std::vector<DragCameraKey> keys) {
    ChaseCamera camera(
        find_car_info(load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"))), "RX7"));
    camera.set_drag_camera(DragCamera(std::move(keys), kRouteLength));
    return camera;
}

}  // namespace

NFSU_TEST_DATA(drag_camera_keys_of_tracks) {
    for (const int track : {1201, 1210}) {
        const std::vector<DragCameraKey> keys = keys_of(game_dir, track);
        check(keys.size() == 9, std::to_string(track) + ": nine keys");
        for (size_t i = 1; i < keys.size(); ++i)
            check(keys[i].distance > keys[i - 1].distance, std::to_string(track) + ": keys in the order of the route");
    }
    for (const int track : {1202, 1206, 1207, 1214})
        check(keys_of(game_dir, track).empty(), std::to_string(track) + ": no keys");
}

NFSU_TEST_DATA(drag_camera_by_distance) {
    check(!GameOptions{}.drag_cameras, "off by default: the released game never shows them");
    const std::vector<DragCameraKey> keys = keys_of(game_dir, 1201);
    ChaseCamera camera = camera_with(game_dir, keys);
    ChaseCamera normal = camera_with(game_dir, {});
    float at = 0;
    for (size_t i = 0; i < keys.size(); ++i) {
        const float end = i + 1 < keys.size() ? keys[i + 1].distance : kRouteLength;
        const float middle = (keys[i].distance + end) * 0.5f;
        drive(camera, at, middle);
        drive(normal, at, middle);
        at = middle;
        check(camera.drag_camera_shown() == keys[i].own_camera(), "camera of key " + std::to_string(i));
        check(!normal.drag_camera_shown(), "no keys: the normal camera");
    }
}

NFSU_TEST_DATA(drag_camera_places) {
    const std::vector<DragCameraKey> keys = keys_of(game_dir, 1201);
    ChaseCamera camera = camera_with(game_dir, keys);

    // Key 1 stands in the world: the eye does not go with the car.
    const DragCameraKey& world = keys[1];
    drive(camera, 0, world.distance);
    check(!world.eye_on_car && distance(camera.camera_view().eye, world.eye[0]) < 0.01f, "key 1: eye in the world");

    // Key 3 takes the picture over: the eye glides on with the car, no cut.
    const float before = keys[3].distance - 0.01f;
    drive(camera, world.distance, before);
    check(!camera.drag_camera_shown(), "before key 3 the normal camera");
    const Vec3 eye = camera.camera_view().eye;
    camera.update(car_at(before + kSpeed * kDt), kDt);
    const float jump = distance(camera.camera_view().eye, eye + Vec3{kSpeed * kDt, 0, 0});
    check(camera.drag_camera_shown() && keys[3].take_over, "key 3 takes over");
    check(jump < 0.2f, "without a jump: " + std::to_string(jump) + " m");

    // Key 5 hangs on the car: at its end the eye is where the key says, in the frame of the car.
    const float end = keys[6].distance - 0.001f;
    drive(camera, before + kSpeed * kDt, end);
    check(keys[5].eye_on_car && distance(camera.camera_view().eye, Vec3{end, 0, 0} + keys[5].eye[1]) < 0.05f,
          "key 5: eye on the car");

    // Then the normal camera is back at once, as if it had been on all the time.
    ChaseCamera normal = camera_with(game_dir, {});
    drive(normal, end - 200.0f, end);
    camera.update(car_at(end + kSpeed * kDt), kDt);
    normal.update(car_at(end + kSpeed * kDt), kDt);
    check(!camera.drag_camera_shown() && distance(camera.camera_view().eye, normal.camera_view().eye) < 0.5f,
          "key 6: cut back to the normal camera");
}
