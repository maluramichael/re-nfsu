#include "audio/world_contact.h"

#include <algorithm>
#include <cmath>

namespace nfsu::audio {
bool same_contact(const WorldHitSound& a, const WorldHitSound& b) {
    if (a.other == WorldHitSound::kWall && b.other == WorldHitSound::kWall) {
        if (a.car != b.car) return false;
        if (a.road_polygon || b.road_polygon) return a.road_polygon == b.road_polygon;
        return std::fabs(dot(a.direction, b.direction)) > kSameDirection;
    }
    return std::minmax(a.car, a.other) == std::minmax(b.car, b.other);
}

}  // namespace nfsu::audio
