#include "physics/steering.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

constexpr float kRadToDeg = 57.2958f;               // 0x6cc9f4
constexpr float kSteerThrottleMix = 0.8f;           // 0x6b7384
constexpr float kCounterOnDeg = 7.0f;               // 0x70013c
constexpr float kCounterOffDeg = 5.0f;              // 0x700140
constexpr float kCounterOnSpeed = 13.4108f;         // 0x700148
constexpr float kCounterOffSpeed = 17.8811f;        // 0x70014c
constexpr float kLimitHoldInput = 0.5f;             // 0x6b7388
constexpr float kSteerMaxDeg = 45.0f;               // 0x6cc948
constexpr float kSteerRateBase = 110.0f;            // 0x6b7380
constexpr float kSteerDeadDeg = 1.0f;               // 0x6b7390
constexpr float kSteerCollisionTime = 1.0f;         // 0x6b7394
constexpr float kSteerTopSpeedShare = 0.7f;         // 0x6cca04
constexpr float kCounterCollisionMix = 0.6666667f;  // 0x6ccc98

// LinearTable 0x705fe0 (data 0x705fc0): (0,0.2), (0.2,0.5), (0.5,0.7), (0.7,1).
constexpr float kCollisionSteerT1 = 0.2f;
constexpr float kCollisionSteerT2 = 0.5f;
constexpr float kCollisionSteerT3 = 0.7f;
constexpr float kCollisionSteerV0 = 0.2f;
constexpr float kCollisionSteerV1 = 0.5f;
constexpr float kCollisionSteerV2 = 0.7f;
constexpr float kCollisionSteerV3 = 1.0f;

float collision_steer_factor(float elapsed) {
    if (elapsed <= 0.0f) return kCollisionSteerV0;
    if (elapsed < kCollisionSteerT1)
        return kCollisionSteerV0 + (kCollisionSteerV1 - kCollisionSteerV0) * (elapsed / kCollisionSteerT1);
    if (elapsed < kCollisionSteerT2)
        return kCollisionSteerV1 + (kCollisionSteerV2 - kCollisionSteerV1) *
                                       ((elapsed - kCollisionSteerT1) / (kCollisionSteerT2 - kCollisionSteerT1));
    if (elapsed < kCollisionSteerT3)
        return kCollisionSteerV2 + (kCollisionSteerV3 - kCollisionSteerV2) *
                                       ((elapsed - kCollisionSteerT2) / (kCollisionSteerT3 - kCollisionSteerT2));
    return kCollisionSteerV3;
}

}  // namespace

// 0x460a80: angle limit from speed, pedals and the averaged input.
float Steering::limit_deg(const SteeringFrame& f, float average) {
    const float v = f.forward_speed;
    const float pedals = 1.0f - ((f.throttle + 1.0f) - (f.handbrake + f.brake) * 0.5f) * 0.5f;
    float limit = dyn::kSteerInput(std::fabs(average)) *
                  ((pedals * dyn::kSteerSpeed(v) * kSteerThrottleMix + 1.0f) * dyn::kSteerMax(v));
    float collision_factor = 0.0f;
    if (f.collision_age >= 0.0f && f.collision_age < kSteerCollisionTime) {
        const float ratio = f.forward_speed / (f.top_speed * kSteerTopSpeedShare);
        const float speed_factor = ratio <= 1.0f ? ratio : 1.0f;
        collision_factor = collision_steer_factor(f.collision_age);
        limit = ((1.0f - collision_factor) * (1.0f - speed_factor) + collision_factor) * limit;
    }
    const float slip_deg = std::fabs(f.slip_angle * kRadToDeg);
    if (!countersteer_) {
        if (slip_deg > kCounterOnDeg && f.speed >= kCounterOnSpeed) countersteer_ = true;
    } else if (slip_deg < kCounterOffDeg || f.speed < kCounterOffSpeed) {
        countersteer_ = false;
    }
    if (f.input * f.slip_angle < 0) {
        // Counter steering: the limit follows the slip angle (drift 0x705f34, else 0x705f20).
        if (countersteer_ || slip_deg > limit) {
            const float k = (f.drift ? dyn::kCounterSteer : dyn::kCounterSteerStreet)(std::fabs(f.input));
            limit = (collision_factor * kCounterCollisionMix + 1.0f) * k * slip_deg;
            if (k * kSteerMaxDeg < limit) limit = k * kSteerMaxDeg;
        }
    } else if (std::fabs(average) >= kLimitHoldInput) {
        // 0x460d74: while the key is held the limit does not drop (decay 0x6b738c = 0 degrees/s).
        limit = std::max(limit, limit_prev_);
    }
    limit = std::min(limit, kSteerMaxDeg);
    limit_prev_ = limit;
    return limit;
}

void Steering::update(const SteeringFrame& f, float ratio) {
    const float input = std::clamp(f.input, -1.0f, 1.0f);
    const float average = input_.add(input, f.now);
    // 0x460970: target = limit * input * phys+0x270, capped at 45 on the upper side.
    const float target = std::min(limit_deg(f, average) * input * ratio, kSteerMaxDeg);
    // 0x460de0: steering rate in degrees/s.
    const float in_rate = f.dt > 0 ? std::fabs((input - input_prev_) / f.dt) : 0.0f;
    const float rate = dyn::kSteerRateInput(std::fabs(average)) * input_rate_.add(dyn::kSteerRate(in_rate), f.now) *
                       dyn::kSteerSpeed(f.forward_speed) * kSteerRateBase;
    input_prev_ = input;
    const float step = rate * f.dt;
    float next = std::max(std::min(target, degrees_ + step), degrees_ - step);
    if (std::fabs(next) < kSteerDeadDeg) next = 0;
    hold(next);
}

// Driver+0x70 is a short (65536 = 360 degrees).
void Steering::hold(float degrees) {
    const int units = static_cast<int>(degrees * 65536.0f) / 360;
    degrees_ = static_cast<float>(static_cast<int16_t>(units)) * (360.0f / 65536.0f);
}

}  // namespace nfsu
