#pragma once
// Which voice a new hit gets when only a few may sound. Speed.exe 1.4: 0x52fb60.
#include <cmath>

#include "core/math.h"

namespace nfsu::audio {

// A free voice, or the one that matters least: the player's own hits come first, then the nearest. nullptr: all matter
// more than the new hit. A voice has rest (s in which it counts as sounding) and hit (position, by_player).
template <class Voices, class Hit>
auto voice_for_hit(Voices& voices, const Hit& hit, const Vec3& ear) -> decltype(&voices[0]) {
    const auto distance = [&](const Hit& h) {
        const Vec3 way = h.position - ear;
        return std::sqrt(dot(way, way));
    };
    const auto matters_less = [&](const Hit& a, const Hit& b) {
        if (a.by_player != b.by_player) return b.by_player;
        return distance(a) > distance(b);
    };
    auto* least = &voices[0];
    for (auto& v : voices) {
        if (v.rest <= 0) return &v;
        if (matters_less(v.hit, least->hit)) least = &v;
    }
    return matters_less(least->hit, hit) ? least : nullptr;
}

}  // namespace nfsu::audio
