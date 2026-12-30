#include "scene/fe_free_look.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

// 0x6cc7dc. The original multiplies this with the frame time and 60, so there a slow frame turns further for the same
// way of the mouse. Here it is always the value of 60 frames per second.
constexpr float kDegreesPerPoint = 0.5f;
constexpr float kLowest = 85.0f, kHighest = 140.0f;  // elevation, 0x6b6cfc and 0x6b6cf8
constexpr float kRollPerSecond = 75.0f;              // degrees, 0x6b6d3c
constexpr float kFovPerSecond = 50.0f;               // degrees, 0x6b6d40
constexpr float kMetresPerSecond = 2.2f;             // offset 0x6b6d44, target 0x6b6d48

float distance_of(Vec3 v) {
    return std::sqrt(dot(v, v));
}

}  // namespace

FeCameraParams fe_camera_turned(const FeCameraParams& camera, float dx, float dy) {
    FeCameraParams p = camera;
    p.yaw = std::fmod(p.yaw + dx * kDegreesPerPoint, 360.0f);
    if (p.yaw < 0) p.yaw += 360.0f;
    p.elevation = std::clamp(p.elevation + dy * kDegreesPerPoint, kLowest, kHighest);
    return p;
}

FeCameraParams fe_camera_settled(const FeCameraParams& camera, float dt) {
    FeCameraParams rest = FeCameraParams::orbit();
    rest.yaw = camera.yaw;
    rest.elevation = camera.elevation;
    // The distance is our own addition: in the original it is 6 in every view, ours come closer to the parts.
    const double seconds =
        std::max({std::fabs(rest.roll - camera.roll) / kRollPerSecond, std::fabs(rest.fov - camera.fov) / kFovPerSecond,
                  distance_of(rest.offset - camera.offset) / kMetresPerSecond,
                  distance_of(rest.target - camera.target) / kMetresPerSecond,
                  std::fabs(rest.distance - camera.distance) / kMetresPerSecond});
    return seconds <= dt ? rest : FeCameraParams::blend(camera, rest, float(dt / seconds));
}

}  // namespace nfsu
