#include "audio/world_contact.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
namespace {

constexpr float kSameWall = 0.8f;  // cosine between two impulses, 0x6cc95c

}  // namespace

bool same_contact(const WorldHitSound& a, const WorldHitSound& b) {
    if (a.other == WorldHitSound::kWall && b.other == WorldHitSound::kWall)
        return a.car == b.car && std::fabs(dot(a.direction, b.direction)) > kSameWall;
    return std::minmax(a.car, a.other) == std::minmax(b.car, b.other);
}

}  // namespace nfsu::audio
