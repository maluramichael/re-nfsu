#pragma once
// From which side the player hears a place.
#include "core/math.h"

namespace nfsu::audio {

// Angle in the plane from the direction look of the camera at ear, in radians, positive to the left.
float heard_angle(const Vec3& ear, const Vec3& look, const Vec3& from);

}  // namespace nfsu::audio
