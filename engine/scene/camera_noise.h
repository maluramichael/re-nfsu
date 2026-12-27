#pragma once
// The camera trembles with speed (Camera::ApplyNoise 0x483640, fractal noise 0x47d780). In the race the original runs
// it with a table whose factor is 0 (0x6b6eb8); only in a drag race it takes 0x6b6f08 and the picture moves.
#include <cstdint>

#include "core/math.h"

namespace nfsu {

struct CameraMotion {
    Vec3 eye_velocity;     // world, m/s
    bool nitrous = false;  // burning
    double seconds = 0;    // game clock
    uint16_t fov = 0;      // CameraView::fov
};

// 0 up to 10 m/s, 0.95 from 100 m/s on, a little more with nitrous.
float camera_noise_strength(const CameraMotion& motion);
// Six octaves, a value about every whole t, always the same for the same t.
float fractal_noise(float t);
// The view with the noise of this moment.
Mat4 apply_camera_noise(const Mat4& view, const CameraMotion& motion);

}  // namespace nfsu
