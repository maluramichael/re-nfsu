#include "physics/assists.h"

#include <cmath>

namespace nfsu {
namespace {

constexpr float kFrontSplit = 0.2f;        // 0x6cc960
constexpr float kFrontMaxSpeed = 44.7f;    // 0x6b7138
constexpr float kFrontPitchGain = -1.75f;  // 0x6b7140

}  // namespace

Vec3 front_drive_torque(const FrontDriveFrame& f) {
    if (f.rear_drive_split >= kFrontSplit || f.wheels_on_ground != 4 ||
        std::sqrt(dot(f.velocity, f.velocity)) >= kFrontMaxSpeed || !(f.front_long[0] > 0) || !(f.front_long[1] > 0))
        return {};
    const Vec3 force = f.axis[0] * (f.front_long[0] + f.front_long[1]);
    return cross(Vec3{0, 0, -f.cg_height}, force) * kFrontPitchGain;
}

}  // namespace nfsu
