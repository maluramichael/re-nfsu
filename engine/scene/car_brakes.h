#pragma once
// Brake discs (Cars/BRAKES, slot 16) as the brake pass of Render 0x56dc30 draws them: one per wheel, at the height of
// the marker MARKER_BRAKE of the wheel solid (CarRenderInfo 0x56a130). They have the steering and the springs of their
// wheel, not the spin and not the width.
#include <cstdint>
#include <vector>

#include "assets/car_parts.h"
#include "assets/solid_markers.h"
#include "core/math.h"

namespace nfsu {

// The wheel solid is that wide; 0x56dc30 scales it in y by width / this (0x6f1ccc).
constexpr float kWheelModelWidth = 0.184f;
// Not from this detail level on.
constexpr int kBrakeLodEnd = 2;

// CALIPER and CALLIPER take the brake colour of slot 39.
[[nodiscard]] bool is_caliper_material(uint32_t material);

struct BrakeMount {
    float lateral = 0;              // across the car after the wheel matrix, as CarWheelMount::lateral
    Mat4 local = Mat4::identity();  // disc solid -> wheel
};

// track is the outer face of the wheel with the sign of its side, markers are those of the LOD A wheel solid.
[[nodiscard]] BrakeMount brake_mount(float track, float width, const std::vector<SolidMarker>& wheel_markers);

}  // namespace nfsu
