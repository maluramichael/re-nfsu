#pragma once
// Where the player's car is in a tunnel: zones of type 5 of the track (Speed.exe 1.4 0x52b2d0). The rush at the
// mouth of a tunnel is in tunnel_rush.h, the reflection of the exhaust in engine_sound.h.
#include <vector>

#include "assets/track_data.h"
#include "core/math.h"

namespace nfsu::audio {

struct TunnelPlace {
    bool inside = false;
    bool rush = false;        // this tunnel rushes when the car enters or leaves it (zone +0x7c)
    float left_share = 0.5f;  // way to the left wall out of the way between both walls, 0..1
};

// look: direction of the camera, the walls are looked for to its left and right.
[[nodiscard]] TunnelPlace find_tunnel(const std::vector<TrackZone>& zones, const Vec3& car, const Vec3& look);

}  // namespace nfsu::audio
