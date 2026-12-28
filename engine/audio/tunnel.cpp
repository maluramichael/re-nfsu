#include "audio/tunnel.h"

#include <cmath>
#include <cstddef>

namespace nfsu::audio {
namespace {

// Way from p along direction to the first edge of the zone, 0 without one (0x443e00).
float way_to_wall(const TrackZone& zone, const Vec3& p, const Vec3& direction) {
    float best = 0;
    const size_t n = zone.polygon.size();
    for (size_t i = 0; i < n; ++i) {
        const Vec3 start = zone.polygon[i] - p, edge = zone.polygon[(i + 1) % n] - zone.polygon[i];
        const float across = direction.x * edge.y - direction.y * edge.x;
        if (std::fabs(across) < 1e-6f) continue;
        const float along = (start.x * edge.y - start.y * edge.x) / across;
        const float on_edge = (start.x * direction.y - start.y * direction.x) / across;
        if (along >= 0 && on_edge >= 0 && on_edge <= 1 && (best == 0 || along < best)) best = along;
    }
    return best;
}

}  // namespace

TunnelPlace find_tunnel(const std::vector<TrackZone>& zones, const Vec3& car, const Vec3& look) {
    TunnelPlace place;
    for (const TrackZone& zone : zones) {
        if (zone.type != ZoneTunnel || (zone.z_limit != 0 && car.z > zone.z_limit) || !zone.contains(car.x, car.y))
            continue;
        const Vec3 to_left = normalize({-look.y, look.x, 0});
        const float left = way_to_wall(zone, car, to_left), right = way_to_wall(zone, car, to_left * -1.0f);
        place.inside = true;
        place.rush = zone.tail[0] == 1;
        if (left + right > 0) place.left_share = left / (left + right);
        break;
    }
    return place;
}

}  // namespace nfsu::audio
