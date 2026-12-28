#include "audio/hearing.h"

#include <cmath>

namespace nfsu::audio {

float heard_angle(const Vec3& ear, const Vec3& look, const Vec3& from) {
    constexpr float kTurn = 6.28318531f;
    const Vec3 way = from - ear;
    return std::remainder(std::atan2(way.y, way.x) - std::atan2(look.y, look.x), kTurn);
}

}  // namespace nfsu::audio
