#pragma once
// The places beside a track that make a sound when the player's car passes them: lamp posts, pillars and crossings.
// They are the spheres of kind 0x10007 in chunk 0x36003 (in 0x80036000) of TRACKB<id>.lzc, 32 bytes each: +4 kind, +8
// name hash, +0xc bits of the race directions, +0x10 centre, +0x1c radius (Speed.exe 1.4, query 0x58e2e0, use
// 0x4281e0).
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

struct SoundSphere {
    enum class Kind : uint8_t { LampPost, Pillar, Intersection };
    enum class Direction : uint32_t { Forwards = 1, Backwards = 2 };
    Kind kind = Kind::LampPost;
    uint32_t directions = 0;  // bits of Direction
    Vec3 centre;
    float radius = 0;  // m

    bool contains(const Vec3& p) const {
        const Vec3 way = p - centre;
        return dot(way, way) < radius * radius;
    }
};

constexpr uint32_t kTriggerContainer = 0x80036000;
constexpr uint32_t kTriggerSpheres = 0x00036003;
// rows: the chunk from its first row on. Spheres of other kinds and with unknown names are left out.
[[nodiscard]] std::vector<SoundSphere> read_sound_spheres(const ByteView& rows);

}  // namespace nfsu
