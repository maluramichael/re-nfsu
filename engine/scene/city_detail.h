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

// Consecutive flares (four corners each) with one texture as one triangle list: the same triangles in the same
// order, one draw call instead of one per flare.
template <typename Draw>
void for_each_flare_run(const std::vector<FlareVertex>& quads, const std::vector<uint32_t>& textures, Draw&& draw) {
    std::vector<FlareVertex> batch;
    batch.reserve(quads.size() / 2);
    for (size_t k = 0; k < textures.size();) {
        const uint32_t texture = textures[k];
        batch.clear();
        while (k < textures.size() && textures[k] == texture) {
            const FlareVertex* v = &quads[k * 4];
            batch.insert(batch.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            ++k;
        }
        draw(texture, batch);
    }
}

}  // namespace nfsu::city_detail
