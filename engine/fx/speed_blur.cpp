#include "fx/speed_blur.h"

#include <cmath>

namespace nfsu::fx {

using namespace speed_blur_const;

float step_special_ramp(float n, bool special_camera) {
    // 0x40cd49..0x40cd9e: fild Marke, |n - Marke| > 1/255 (double), dann n < Marke -> +0.2, sonst -0.1.
    const float flag = special_camera ? 1.0f : 0.0f;
    if (std::fabs(double(n) - double(flag)) > kRampEpsilon) n = n < flag ? n + kRampUp : n - kRampDown;
    return n;
}

SpeedBlurFrame evaluate_speed_blur(Vec3 view_velocity, float speed, float special) {
    SpeedBlurFrame f;
    f.speed = speed;
    f.special = special;

    // 0x40ce0c..0x40ce6a: Richtung im Ansichtsraum, nur über 1e-5 normiert (Vec3Normalize 0x567450).
    float a = 0, b = 0, c = 0;
    float v[4] = {0, 0, 0, 0};
    if (speed > kMinSpeed) {
        const float len = std::sqrt(dot(view_velocity, view_velocity));
        if (len > 0) {
            a = view_velocity.x / len;
            b = view_velocity.y / len;
            c = view_velocity.z / len;
        }
        v[0] = a + c;
        v[1] = b + c;
        v[2] = a - c;
        v[3] = b - c;
    }

    // 0x40ce6e..0x40cee6: Grundwert aus dem Tempo, t = Grundwert + 1.1 n (double), Deckel 0.65.
    float base;
    if (speed <= kSpeedStart)
        base = 0.0f;
    else if (!(speed < kSpeedFull))
        base = 1.0f;
    else
        base = (speed - kSpeedStart) / (kSpeedFull - kSpeedStart);
    float t = static_cast<float>(double(special) * kSpecialWeight + double(base));
    if (t > kMaxStrength) t = kMaxStrength;
    f.strength = t;

    // 0x40ceea: unter 1/255 entfällt alles.
    if (t < kMinStrength) return f;
    f.active = true;

    // 0x40ceff..0x40cf70: s = ((n * 0.5) + 1) * 0.00625 * t, je Abgriff v * s * 1.2.
    const float s = (special * kSpecialStreak + 1.0f) * kStreakPerTap * t;
    for (int k = 0; k < 4; ++k) {
        f.pass1[size_t(k)] = v[k] * s * kStreakScale;
        f.pass2[size_t(k)] = static_cast<float>(double(f.pass1[size_t(k)]) * kSecondPass);  // 0x40cfb5..0x40d001
    }

    // 0x40d00a..0x40d032: w = min(1.5 t, 1) * 255, _ftol schneidet ab.
    float w = t * kBlendScale;
    if (w > 1.0f) w = 1.0f;
    f.blend = static_cast<uint8_t>(static_cast<int>(w * 255.0f));
    return f;
}

void move_blur_centre(SpeedBlurFrame& frame, float up) {
    for (std::array<float, 4>* pass : {&frame.pass1, &frame.pass2}) {
        float& top = (*pass)[1];
        float& bottom = (*pass)[3];
        const float shift = up * (top - bottom) * 0.5f;  // half the difference is the part c of the way ahead
        top -= shift;
        bottom -= shift;
    }
}

SpeedBlurFrame SpeedBlur::update(Vec3 eye, const Mat4& view, float dt, bool special_camera) {
    // Geschwindigkeit wie Camera::SetCameraMatrix 0x47d070: (Position - vorige) / dt, nach einem Schnitt 0.
    // Smooth in view space: road bumps and camera shake change the eye height and the view rotation every
    // frame; the raw derivative makes the streak direction and strength jitter, increasingly with speed.
    const bool sample = !fresh_ && dt > 0;
    Vec3 velocity;
    if (sample) velocity = (eye - previous_eye_) * (1.0f / dt);
    fresh_ = false;
    previous_eye_ = eye;

    special_ = step_special_ramp(special_, special_camera);
    // 0x5ac443 mit dem Kameraobjekt (Matrix +0, w = 0): nur Drehung.
    const Vec3 rotated{velocity.x * view.m[0][0] + velocity.y * view.m[1][0] + velocity.z * view.m[2][0],
                       velocity.x * view.m[0][1] + velocity.y * view.m[1][1] + velocity.z * view.m[2][1],
                       velocity.x * view.m[0][2] + velocity.y * view.m[1][2] + velocity.z * view.m[2][2]};
    if (sample) {
        if (!have_velocity_) {
            // First valid sample (after start or a cut): take it as is so the first real frame has the
            // original strength instead of a one-frame ramp from zero.
            smoothed_velocity_ = rotated;
            have_velocity_ = true;
        } else {
            float alpha = 1.0f - std::exp(-dt / speed_blur_const::kSmoothingTime);
            if (alpha > speed_blur_const::kMaxFrameAlpha) alpha = speed_blur_const::kMaxFrameAlpha;
            if (alpha < 0.0f) alpha = 0.0f;
            smoothed_velocity_ = smoothed_velocity_ + (rotated - smoothed_velocity_) * alpha;
        }
    }
    const float speed = std::sqrt(dot(smoothed_velocity_, smoothed_velocity_));
    return evaluate_speed_blur(smoothed_velocity_, speed, special_);
}

}  // namespace nfsu::fx
