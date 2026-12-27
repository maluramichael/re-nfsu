// Places and picture of the jump camera (scene/jump_shot) on a straight road, values from Speed.exe 1.4 (0x42c4b0,
// 0x42c6d0, 0x485c00), and the road preview on a network built by hand.
#include <cmath>
#include <vector>

#include "assets/track_data.h"
#include "check.h"
#include "scene/camera_math.h"
#include "scene/jump_shot.h"
#include "straight_road.h"

using namespace nfsu;
using nfsu::test::check;
using nfsu::test::straight_road;

namespace {

bool near3(Vec3 a, Vec3 b, float eps = 0.01f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

ChaseTarget car_at(Vec3 position, Vec3 velocity) {
    ChaseTarget car;
    car.position = position;
    car.velocity = velocity;
    car.route_distance = position.x;
    return car;
}

// Where a point of the world stands in the picture, as a share of half the picture (the plain field of view).
struct OnScreen {
    float right = 0, up = 0;
};
OnScreen screen(const CameraView& v, Vec3 p) {
    const auto axis = [&](size_t k) {
        return p.x * v.view.m[0][k] + p.y * v.view.m[1][k] + p.z * v.view.m[2][k] + v.view.m[3][k];
    };
    const float half = camera::tan16(v.fov >> 1) * axis(2);
    return {axis(0) / half, axis(1) / half};
}

}  // namespace

NFSU_TEST(jump_shot_places) {
    // Nodes at 10, 20, ... : the first one 75 m behind the first is number 8, the eye stands two before it.
    const ChaseTarget car = car_at({1, 0, 2}, {40, 3, 0});  // flies to the left (+y)
    const auto shot = find_jump_shot(straight_road(car.position, 40), car, nullptr);
    check(shot.has_value(), "the road is long enough");
    if (!shot) return;
    check(near3(shot->takeoff, {70, -6, 1}), "take-off: right edge of node 6, 2 m inside, 1 m up");
    check(near3(shot->landing, {30, 6, 1}), "landing: left edge of node 2");
    check(shot->route_from == 1 && shot->route_to == 70, "the picture runs from the car to the node of the eye");

    const ChaseTarget to_right = car_at({1, 0, 2}, {40, -3, 0});
    const auto other = find_jump_shot(straight_road(to_right.position, 40), to_right, nullptr);
    check(other && near3(other->takeoff, {70, 6, 1}) && other->side == -shot->side, "the other way round");
}

NFSU_TEST(jump_shot_road_too_short) {
    const ChaseTarget car = car_at({1, 0, 2}, {40, 3, 0});
    std::vector<RoadStep> road = straight_road(car.position, 40);
    road.resize(8);  // ends 70 m after its first node
    check(!find_jump_shot(road, car, nullptr), "nothing 75 m ahead: no camera");
    check(!find_jump_shot({}, car, nullptr), "no road: no camera");
    road = straight_road(car.position, 40);
    road.erase(road.begin() + 1, road.begin() + 6);
    check(!find_jump_shot(road, car, nullptr), "four nodes are not enough");
}

NFSU_TEST(jump_shot_changes_side_when_line_leaves_road) {
    const ChaseTarget car = car_at({1, 0, 2}, {40, 3, 0});
    std::vector<RoadStep> road = straight_road(car.position, 40);
    for (size_t i = 2; i < 5; ++i) road[i].clear_right = 1;  // the way to the right eye leaves the road here
    const auto shot = find_jump_shot(road, car, nullptr);
    check(shot && near3(shot->takeoff, {70, 6, 1}) && near3(shot->landing, {30, -6, 1}), "both eyes change sides");
}

NFSU_TEST(jump_shot_picture) {
    const ChaseTarget start = car_at({1, 0, 2}, {40, 3, 0});
    auto shot = find_jump_shot(straight_road(start.position, 40), start, nullptr);
    check(shot.has_value(), "a shot");
    if (!shot) return;
    const ChaseTarget half_way = car_at({36, 0, 5}, {40, 3, 0});
    const CameraView takeoff = jump_view(*shot, JumpPicture::TakeOff, half_way);
    check(takeoff.fov == 3640, "take-off: 20 degrees, wherever the car is");
    const OnScreen at = screen(takeoff, half_way.position);
    check(std::fabs(std::fabs(at.right) - 0.4f) < 0.02f && std::fabs(at.up + 0.2f) < 0.02f,
          "the car stands 0.4 beside and 0.2 below the middle");

    start_landing(*shot, half_way, nullptr);
    check(near3(shot->landing, {30, 6, 5}), "landing eye at least as high as the car");
    check(jump_view(*shot, JumpPicture::Landing, half_way).fov == 3640, "landing starts with 20 degrees");
    const CameraView end = jump_view(*shot, JumpPicture::Landing, car_at({90, 0, 1}, {40, 3, 0}));
    check(end.fov == camera::ftol(12.25f * 182.044f), "and ends with 12.25 at the node of the first eye");
    check(near3(end.eye, shot->landing, 1e-6f), "the eye stands still");
    check(screen(end, {90, 0, 1}).right * at.right < 0, "the car is on the other side of the picture");
}

NFSU_TEST(jump_camera_blocked_places) {
    check(jump_camera_blocked(1001, {1416, -905, 0}) && jump_camera_blocked(1002, {1285, -908, 50}), "0x42c4b0");
    check(!jump_camera_blocked(1001, {1416, -879, 0}) && !jump_camera_blocked(1003, {1416, -905, 0}),
          "40 m around, only on their track");
}

namespace {

// Two roads: 0 along +x from 0 to 190 m, 1 along +y from (100, 0), with a branch from one to the other.
RoadNetwork branching_roads(uint8_t kind) {
    RoadNetwork net;
    for (int k = 0; k < 2; ++k) {
        RoadSection s;
        s.id = k;
        for (int i = 0; i < 20; ++i) {
            RoadNode n;
            const float d = float(i) * 10.0f;
            n.position = k == 0 ? Vec3{d, 0, 0} : Vec3{100, d, 0};
            n.forward = k == 0 ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            n.backward = n.forward * -1.0f;
            n.width_left = 6;
            n.width_right = 9;
            n.cross_slope = 0.1f;
            n.route_distance = d;
            s.nodes.push_back(n);
        }
        net.section_index[size_t(k)] = k;
        net.sections.push_back(s);
    }
    RoadLink link;
    link.from_node = 10;
    link.to_section = 1;
    link.racer_kind = kind;
    net.links.push_back(link);
    net.sections[0].nodes[10].link[0] = 0;
    return net;
}

enum class Way { Forward, Reverse };

Route line_route(Way way) {
    TrackData data;
    RoutePath path;
    path.closed = false;
    path.first_node = 0;
    path.end_node = 20;
    path.length = 190;
    data.paths.push_back(path);
    for (int i = 0; i < path.end_node; ++i) {
        RouteNode n;
        n.x = n.distance = float(i) * 10.0f;
        n.y = 0;
        data.nodes.push_back(n);
    }
    return Route(data, way == Way::Reverse);
}

}  // namespace

NFSU_TEST(road_preview_follows_the_race) {
    const Route route = line_route(Way::Forward);
    const auto along = road_preview(branching_roads(0), route, {0, {21, 1, 1}, 10});
    check(!along.empty() && along.front().node.x == 30, "starts in front of the car");
    check(along.size() == 9 && along.back().node.x == 110, "ten nodes with the one behind the car, at least 50 m");
    check(near3(along.front().point(2), {30, -2, 0.2f}), "across is right of the way, the slope counts");
    check(along.front().left == -6 && along.front().right == 9, "edges in race direction");
    check(road_preview(branching_roads(0), route, {0, {21, 1, 1}, 45}).back().node.x == 120, "two seconds of way");

    const auto turned = road_preview(branching_roads(2), route, {0, {61, 1, 1}, 40});
    check(turned.back().node.y > 0 && turned.back().node.x == 100, "a branch of kind 2 is taken");
    check(road_preview(branching_roads(3), route, {0, {61, 1, 1}, 40}).back().node.x == 100, "kind 3 ends the road");

    const auto back = road_preview(branching_roads(0), line_route(Way::Reverse), {0, {99, 1, 1}, 10});
    check(!back.empty() && back.front().node.x == 90 && back.front().left == -9 && back.front().right == 6 &&
              back.front().route_distance == 100,
          "in reverse the edges change sides");
}
