#include "audio/hearing.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
namespace {

constexpr float kPi = 3.14159265f, kHalfPi = kPi / 2;

float reach_volume(float meters, const SoundReach& reach) {
    const float s = std::clamp((meters - reach.near_m) / (reach.far_m - reach.near_m), 0.0f, 1.0f) * kHalfPi;
    return (1.0f - std::sin(s)) * std::cos(s);
}

}  // namespace

float heard_angle(const Vec3& ear, const Vec3& look, const Vec3& from) {
    constexpr float kTurn = 6.28318531f;
    const Vec3 way = from - ear;
    return std::remainder(std::atan2(way.y, way.x) - std::atan2(look.y, look.x), kTurn);
}

float distance_volume(const SoundReaches& reaches, float meters, float angle) {
    // Between two of the four directions the volumes are mixed linearly.
    const float quarter = std::clamp(std::fabs(std::remainder(angle, 2 * kPi)) / kHalfPi, 0.0f, 2.0f);
    const float side = reach_volume(meters, reaches.side);
    if (quarter <= 1) return reach_volume(meters, reaches.front) * (1 - quarter) + side * quarter;
    return side * (2 - quarter) + reach_volume(meters, reaches.back) * (quarter - 1);
}

Heard heard_from(const SoundReaches& reaches, const Vec3& ear, const Vec3& look, const Vec3& from) {
    const Vec3 way = from - ear;
    const float angle = heard_angle(ear, look, from);
    return {distance_volume(reaches, std::sqrt(dot(way, way)), angle), -std::sin(angle)};
}

int engine_side(const EngineSideRule& rule, const CarView& view) {
    if (view.hood) return std::clamp(rule.hood, 0, kFullEngineSide);
    // How far the camera has turned from behind the car to its front (0x52e8c0).
    const Vec3 way = view.position - view.ear;
    const float lengths = std::hypot(way.x, way.y) * std::hypot(view.forward.x, view.forward.y);
    const float cosine = lengths > 0.01f ? (way.x * view.forward.x + way.y * view.forward.y) / lengths : 1.0f;
    const float turn = std::acos(std::clamp(cosine, -1.0f, 1.0f));
    return std::clamp(rule.behind + static_cast<int>(turn / kPi * static_cast<float>(kFullEngineSide)), 0,
                      kFullEngineSide);
}

}  // namespace nfsu::audio
