#include "game/opponent_steering.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/sim_math.h"

namespace nfsu {
namespace {

using SpeedCurve = std::array<float, 10>;
constexpr float kCurveSpeed = 160.0f;  // m/s at the end of every curve

constexpr float kLookAheadShare = 0.9f;  // for every class (0x7004ec)
// 0x706118 with the values at 0x70049c, m.
constexpr SpeedCurve kLookAhead{8.0f, 12.0f, 17.0f, 25.0f, 33.0f, 39.0f, 45.8f, 49.4f, 53.1f, 55.9f};
// Gains for the error, its slope and its integral (0x7060c8, 0x7060dc, 0x706104).
constexpr SpeedCurve kProportional{0.328f, 0.22f, 0.148f, 0.115f, 0.09f, 0.074f, 0.057f, 0.049f, 0.043f, 0.04f};
constexpr SpeedCurve kDerivative{0.0f,     0.075829f, 0.075829f, 0.073826f, 0.060403f,
                                 0.04698f, 0.04698f,  0.040268f, 0.040268f, 0.040268f};
constexpr SpeedCurve kIntegral{0.21f, 0.244f, 0.267f, 0.29f, 0.305f, 0.321f, 0.328f, 0.336f, 0.341f, 0.344f};
// They grow from class 0 to class 3 up to these factors (0x70612c, 0x706140, 0x706154).
constexpr float kSlowestClass = 3.0f;
constexpr float kProportionalSlowest = 1.2f;
constexpr float kDerivativeSlowest = 2.0f;
constexpr float kIntegralAll = 3.0f;

constexpr float kMostIntegral = 0.1047198f;  // rad, 6 degrees (0x77a494, set at 0x689ff0)
constexpr float kMostSlope = 1.0f;           // rad/s (0x6b73ac)
constexpr float kMostAngle = 0.7853982f;     // rad, 45 degrees (0x6ccd70)
constexpr float kWallHitGain = 100.0f;       // full lock for almost any error (0x6ccd64)

// Up to 10 m/s only the heading counts, from 20 m/s on the direction of movement is the second error (0x7060c0).
constexpr float kMovementFrom = 10.0f, kMovementFull = 20.0f;
// The further the two are apart, the more the heading counts (0x7060a8): 0.3 at 10 degrees, 1 at 30.
constexpr float kApartFrom = 0.1745329f, kApartFull = 0.5235988f;
constexpr float kHeadingShare = 0.3f;

// Most change of the angle per second over the speed, in parts of 45 degrees (0x7061a4 with 0x7005f8).
constexpr SpeedCurve kRate{4.0f, 2.0f, 1.0f, 0.5f, 0.27f, 0.14f, 0.1f, 0.1f, 0.1f, 0.1f};
constexpr float kRateFactor = 4.0f;  // 0x6b7488
constexpr float kRateBack = 2.0f;    // 0x6b748c, towards the middle

float at_speed(const SpeedCurve& curve, float speed) {
    const float x = std::clamp(speed / kCurveSpeed, 0.0f, 1.0f) * float(curve.size() - 1);
    const size_t i = std::min(size_t(x), curve.size() - 2);
    return curve[i] + (curve[i + 1] - curve[i]) * (x - float(i));
}

float share(float x, float from, float to) {
    return std::clamp((x - from) / (to - from), 0.0f, 1.0f);
}

// Angle from direction a to direction b, positive to the left.
float turn(Vec3 a, Vec3 b) {
    return sim::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y);
}

}  // namespace

float opponent_look_ahead(float speed) {
    return at_speed(kLookAhead, speed) * kLookAheadShare;
}

void OpponentSteering::release() {
    heading_.clear();
    movement_.clear();
    angle_ = 0;
}

float OpponentSteering::limit_rate(float wanted, float speed, float dt) const {
    const bool back = angle_ > 0 ? wanted < angle_ : angle_ < 0 && wanted > angle_;
    const float step = at_speed(kRate, speed) * kRateFactor * (back ? kRateBack : 1.0f) * kMostAngle * dt;
    return angle_ + std::clamp(wanted - angle_, -step, step);
}

float OpponentSteering::update(const VehicleState& car, Vec3 target, float sign, float dt) {
    const float speed = car.speed();
    const Vec3 way = target - car.position;
    const float to_heading = turn(car.forward, way);
    const float moving = share(speed, kMovementFrom, kMovementFull);
    const float to_movement = moving > 0 ? moving * turn(car.velocity, way) + (1.0f - moving) * to_heading : to_heading;
    heading_.add(to_heading, dt);
    movement_.add(to_movement, dt);

    const float apart = share(std::fabs(to_heading - to_movement), kApartFrom, kApartFull);
    const float heading = kHeadingShare + (1.0f - kHeadingShare) * apart, movement = 1.0f - heading;
    const float error = heading * to_heading + movement * to_movement;
    const float integral =
        std::clamp(heading * heading_.integral() + movement * movement_.integral(), -kMostIntegral, kMostIntegral);
    const float slope = std::clamp(heading * heading_.slope() + movement * movement_.slope(), -kMostSlope, kMostSlope);

    const float slow = std::clamp(float(car_class_) / kSlowestClass, 0.0f, 1.0f);
    float wanted = at_speed(kProportional, speed) * (1.0f + (kProportionalSlowest - 1.0f) * slow) * error +
                   at_speed(kDerivative, speed) * (1.0f + (kDerivativeSlowest - 1.0f) * slow) * slope +
                   at_speed(kIntegral, speed) * kIntegralAll * integral;
    if (car.just_hit_wall) wanted = kWallHitGain * error;  // 0x45f200
    angle_ = limit_rate(sign * std::clamp(wanted, -kMostAngle, kMostAngle), speed, dt);
    return angle_;
}

}  // namespace nfsu
