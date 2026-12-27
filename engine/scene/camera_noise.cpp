#include "scene/camera_noise.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

#include "scene/camera_math.h"

namespace nfsu {
namespace {

// 0x705b28: metres per second, strength.
constexpr camera::CurvePoint kStrength[] = {{0, 0}, {10, 0}, {40, 0.4f}, {55, 0.8f}, {100, 0.95f}};
constexpr float kNitrousStrength = 0.2f;    // 0x6b6ca4
constexpr float kNitrousFrequency = 1.8f;   // 0x6b6ca8
constexpr float kSidewaysLength = 0.3f;     // |0x6b6cac - 0x6b6cb0|
constexpr float kGain = 0.5f;               // the smaller of 0x6b6cac and 0x6b6cb0, less 1
constexpr uint16_t kReferenceFov = 0x2aaa;  // 0x68ac70, 60 degrees: the angles below are meant for it
constexpr int kOctaves = 6;
constexpr float kRoughness = 0.5f;  // 0x6b701c
constexpr float kQuarter = 16384.0f;

// 0x6b6f08. Two waves per channel: the picture moves by x and y (m), turns about x and y (degrees).
struct Wave {
    float frequency = 0, amplitude = 0;
};
struct Channel {
    Wave first, second;
};
constexpr Channel kMoveX{{7.5f, 0.003f}, {1.0f, 0.0f}};
constexpr Channel kMoveY{{6.875f, 0.002f}, {1.0f, 0.0f}};
constexpr Channel kTurnX{{6.125f, 1.0f}, {25.0f, 0.4f}};
constexpr Channel kTurnY{{5.0f, 0.3f}, {22.5f, 0.2f}};

// -1 to 1 for a whole number (0x47d6c0).
float hash_noise(int32_t i) {
    const uint32_t n = (uint32_t(i) << 13) ^ uint32_t(i);
    const uint32_t bits = (n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu;
    return 1.0f - float(bits) / 1073741824.0f;
}

float value(const Channel& c, float t) {
    return fractal_noise(c.first.frequency * t) * c.first.amplitude +
           fractal_noise(c.second.frequency * t) * c.second.amplitude;
}

// 0x564cd0: 0 to 0x4000 for 0 to 1.
int arc_sine(float s) {
    return camera::ftol(std::asin(std::clamp(s, -1.0f, 1.0f)) / camera::kAngle16ToRad);
}

// A narrower picture turns less, so that the shift on the screen stays the same (0x47d7f0).
int picture_angle(float degrees, uint16_t fov) {
    const int angle = camera::ftol(degrees * 65536.0f) / 360;
    return arc_sine(camera::sin16(angle) * camera::sin16(fov >> 1) / camera::sin16(kReferenceFov >> 1));
}

// How much of the motion goes sideways and up or down in the picture, together kSidewaysLength.
struct Drift {
    float across = 0, up = 0;
};
Drift drift_of(const Mat4& view, Vec3 velocity, float speed) {
    const auto axis = [&](int k) {
        return (velocity.x * view.m[0][k] + velocity.y * view.m[1][k] + velocity.z * view.m[2][k]) / speed;
    };
    const float across = 1.0f - float(arc_sine(std::fabs(axis(2)))) / kQuarter, up = std::fabs(axis(1));
    const float length = std::sqrt(across * across + up * up);
    if (length == 0) return {1.0f, 0.0f};  // 0x567357
    return {across * kSidewaysLength / length, up * kSidewaysLength / length};
}

}  // namespace

float camera_noise_strength(const CameraMotion& motion) {
    const float speed = std::sqrt(dot(motion.eye_velocity, motion.eye_velocity));
    return camera::lookup_clamped(kStrength, std::size(kStrength), speed) + (motion.nitrous ? kNitrousStrength : 0.0f);
}

float fractal_noise(float t) {
    float sum = 0, frequency = 1, amplitude = 1;
    for (int k = 0; k < kOctaves; ++k) {
        const float x = t * frequency, whole = std::floor(x), part = x - whole;
        const auto i = static_cast<int32_t>(whole);
        sum += (hash_noise(i) * (1.0f - part) + hash_noise(i + 1) * part) * amplitude;
        frequency *= 2;
        amplitude *= kRoughness;
    }
    return sum;
}

Mat4 apply_camera_noise(const Mat4& view, const CameraMotion& motion) {
    const float speed = std::sqrt(dot(motion.eye_velocity, motion.eye_velocity));
    const float strength = camera_noise_strength(motion);
    if (strength <= 0 || speed <= 0) return view;
    const Drift drift = drift_of(view, motion.eye_velocity, speed);
    const float across = strength * (1 + strength * (drift.across + kGain));
    const float up = strength * (1 + strength * (drift.up + kGain));
    const float t = float(motion.seconds) * (motion.nitrous ? kNitrousFrequency : 1.0f);
    Mat4 move = Mat4::identity();
    move.m[3][0] = value(kMoveX, t) * across;
    move.m[3][1] = value(kMoveY, t) * up;
    return view * (move * camera::rotation_x(picture_angle(value(kTurnX, t) * up, motion.fov)) *
                   camera::rotation_y(picture_angle(value(kTurnY, t) * across, motion.fov)));
}

}  // namespace nfsu
