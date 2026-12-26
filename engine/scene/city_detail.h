#pragma once
// Shared city render helpers: flare vertices and small math/program selectors used by both backends.
#include <algorithm>
#include <cstdint>

#include "core/math.h"
#include "gfx/world_shaders.h"
#include "scene/world_effects.h"

namespace nfsu::city_detail {

struct FlareVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};

inline Vec3 row3(const Mat4& m, int r) {
    return {m.m[r][0], m.m[r][1], m.m[r][2]};
}

// Starre Umkehrung (Drehung + Verschiebung, wie Matrix_InvertRigid 0x40bc10), für LocalEyePos.
inline Vec3 to_local(const Mat4& world, Vec3 p) {
    const Vec3 d = p - row3(world, 3);
    return {dot(d, row3(world, 0)) / std::max(1e-6f, dot(row3(world, 0), row3(world, 0))),
            dot(d, row3(world, 1)) / std::max(1e-6f, dot(row3(world, 1), row3(world, 1))),
            dot(d, row3(world, 2)) / std::max(1e-6f, dot(row3(world, 2), row3(world, 2)))};
}

inline WorldShaders::Program program_of(WorldEffect e) {
    switch (e) {
        case WorldEffect::Headlight:
            return WorldShaders::Headlight;
        case WorldEffect::Reflect:
            return WorldShaders::Reflect;
        case WorldEffect::HeadlightReflect:
            return WorldShaders::HeadlightReflect;
        case WorldEffect::Bone:
            return WorldShaders::Bone;
        default:
            return WorldShaders::World;  // Platz 5 (car.efx) kommt in der Stadt nicht vor
    }
}

}  // namespace nfsu::city_detail
