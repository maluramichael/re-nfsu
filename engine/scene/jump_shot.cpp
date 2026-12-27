#include "scene/jump_shot.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "physics/ground.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

constexpr float kShotAhead = 75.0f;          // 0x6ccda8, m along the road
constexpr size_t kFewestNodes = 4;           // 0x42c60e: more than this
constexpr size_t kBackFrom = 5;              // nodes from which on the eye stands kBackBy nodes before the last one
constexpr size_t kBackBy = 2;                // 0x42c6d0 case 0xf
constexpr size_t kLandingNode = 2;           // the same
constexpr float kEdgeInset = 2.0f;           // 0x6b7aac, m
constexpr float kEyeHeight = 1.0f;           // m above the road
constexpr float kParallel = 0.0001f;         // 0x6ccab0
constexpr float kFov = 20.0f;                // 0x700b14, degrees
constexpr float kFovStep = 0.25f;            // 0x700b18, degrees per key
constexpr float kFovKeys = 31.0f;            // 0x6ccd34, from the first to the last key
constexpr float kDegreesToAngle = 182.044f;  // 0x6ccd0c
constexpr float kAimSide = 0.4f;             // 0x42c6d0 case 0xf, share of half the picture
constexpr float kAimAbove = 0.2f;            // the same: the camera looks this much above the car
constexpr float kNear = 0.5f;                // 0x6b6cd0, m
constexpr float kBlockedRadius = 40.0f;      // 0x6ccb50, m

struct BlockedPlace {
    int track;
    float x, y;
};
constexpr BlockedPlace kBlocked[] = {
    {1001, 1415.0f, -920.0f},  // 0x6ccdb8, 0x6ccdb4
    {1002, 1290.9f, -905.0f},  // 0x6ccdb0, 0x6ccdac
};

float cross2(Vec3 a, Vec3 b) {
    return a.x * b.y - a.y * b.x;
}

// Do the lines from a to b and from c to d cross, seen from above (0x457180)?
bool cross_over(Vec3 a, Vec3 b, Vec3 c, Vec3 d) {
    const Vec3 ab = b - a, cd = d - c, ac = c - a;
    const float area = cross2(ab, cd);
    if (std::fabs(area) < kParallel) return false;
    const float t = cross2(ac, cd) / area, u = cross2(ac, ab) / area;
    return t >= 0 && t <= 1 && u >= 0 && u <= 1;
}

// The line from the car to the eye stays on the road up to node last (0x457300).
bool sees_along_road(const std::vector<RoadStep>& road, size_t last, Vec3 car, Vec3 eye) {
    return std::all_of(road.begin(), road.begin() + static_cast<std::ptrdiff_t>(last), [&](const RoadStep& s) {
        return cross_over(car, eye, s.point(s.clear_left), s.point(s.clear_right));
    });
}

enum class RoadSide { Left, Right };

Vec3 edge(const RoadStep& s, RoadSide side) {
    return s.point(side == RoadSide::Right ? s.right - kEdgeInset : s.left + kEdgeInset);
}

// Not below the road.
Vec3 above_ground(Vec3 p, const GroundSource* ground) {
    GroundHit hit;
    if (ground && ground->query(p, hit) && !hit.is_wall && p.z < hit.height) p.z = hit.height + kEyeHeight;
    return p;
}

float passed(const JumpShot& shot, float route_distance) {
    const float length = shot.route_to - shot.route_from;
    return length != 0 ? std::clamp((route_distance - shot.route_from) / length, 0.0f, 1.0f) : 0.0f;
}

}  // namespace

bool jump_camera_blocked(int track_id, Vec3 position) {
    return std::any_of(std::begin(kBlocked), std::end(kBlocked), [&](const BlockedPlace& b) {
        return b.track == track_id && std::hypot(position.x - b.x, position.y - b.y) < kBlockedRadius;
    });
}

std::optional<JumpShot> find_jump_shot(const std::vector<RoadStep>& road, const ChaseTarget& car,
                                       const GroundSource* ground) {
    const auto far_node = std::find_if(
        road.begin(), road.end(), [&](const RoadStep& s) { return s.distance - road.front().distance >= kShotAhead; });
    const size_t last = size_t(far_node - road.begin());
    if (far_node == road.end() || last + 1 <= kFewestNodes) return std::nullopt;
    const size_t node = last >= kBackFrom ? last - kBackBy : last;

    // The edge that lies less far ahead in the direction of flight, unless the way there leaves the road.
    const Vec3 right = edge(road[node], RoadSide::Right), left = edge(road[node], RoadSide::Left);
    bool eye_right = dot(right - car.position, car.velocity) <= dot(left - car.position, car.velocity);
    if (!sees_along_road(road, node, car.position, eye_right ? right : left)) eye_right = !eye_right;

    JumpShot shot;
    shot.takeoff = eye_right ? right : left;
    shot.landing = edge(road[kLandingNode], eye_right ? RoadSide::Left : RoadSide::Right);
    shot.side = eye_right ? -kAimSide : kAimSide;
    shot.takeoff.z += kEyeHeight;
    shot.landing.z += kEyeHeight;
    shot.takeoff = above_ground(shot.takeoff, ground);
    shot.route_from = car.route_distance;
    shot.route_to = road[node].route_distance;
    return shot;
}

void start_landing(JumpShot& shot, const ChaseTarget& car, const GroundSource* ground) {
    shot.landing.z = std::max(shot.landing.z, car.position.z);
    shot.landing = above_ground(shot.landing, ground);
    shot.side = -shot.side;
    shot.route_from = car.route_distance;
}

CameraView jump_view(const JumpShot& shot, JumpPicture picture, const ChaseTarget& car) {
    const bool landing = picture == JumpPicture::Landing;
    CameraView v;
    v.eye = landing ? shot.landing : shot.takeoff;
    v.near_plane = kNear;
    const float degrees = landing ? kFov - kFovStep * kFovKeys * passed(shot, car.route_distance) : kFov;
    v.fov = static_cast<uint16_t>(camera::ftol(degrees * kDegreesToAngle));

    Vec3 back = v.eye - car.position;
    const float distance = std::max(std::sqrt(dot(back, back)), 1.0f);
    back = back * (1.0f / distance);
    const float half_picture = camera::tan16(v.fov >> 1) * distance;
    v.target = car.position + cross(back, v.up) * (half_picture * shot.side);
    v.target.z += half_picture * kAimAbove;
    v.view = Mat4::look_at(v.eye, v.target, v.up);
    return v;
}

}  // namespace nfsu
