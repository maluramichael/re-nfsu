#include "scene/car_brakes.h"

namespace nfsu {
namespace {

constexpr uint32_t kCaliperMaterials[] = {0xd6640dff, 0xa3186e2b};  // "CALIPER", "CALLIPER"
constexpr uint32_t kBrakeMarker = 0xea8dfb05;                       // "MARKER_BRAKE"

}  // namespace

bool is_caliper_material(uint32_t material) {
    for (const uint32_t caliper : kCaliperMaterials)
        if (material == caliper) return true;
    return false;
}

BrakeMount brake_mount(float track, float width, const std::vector<SolidMarker>& wheel_markers) {
    const float side = track >= 0 ? 1.0f : -1.0f;
    float inward = width * 0.5f;  // without a marker the disc sits in the middle of the wheel
    for (const SolidMarker& m : wheel_markers)
        if (m.hash == kBrakeMarker) inward = m.matrix.m[3][1] * (width / kWheelModelWidth);
    BrakeMount mount;
    mount.lateral = track - side * inward;
    // Assumption: the left side is the mirror image (0x56dc30 scales by the constants at 0x6b5ddc..e4, their values are
    // not read). Cars draw both sides of a triangle, so mirroring is safe.
    if (side > 0) mount.local.m[1][1] = -1;
    return mount;
}

}  // namespace nfsu
