#pragma once
// Maps the graphics options from nfsu.ini to the render option structs. The switches act in shared code (City,
// RaceEffects, CarEnvironment, CarModel) and therefore work the same on Direct3D 9 and the OpenGL backend.
#include <algorithm>

#include "config/graphics_options.h"
#include "fx/race_effects.h"
#include "scene/world_effects.h"

namespace nfsu::app {

inline WorldRenderOptions world_render_options(const GraphicsSettings& g) {
    WorldRenderOptions o;
    o.headlights = g.headlights;
    o.road_reflection = g.road_reflection;
    o.light_glow = g.light_glow ? 1 : 0;
    o.texture_animation = g.texture_animation ? 1 : 0;
    o.world_detail = g.world_detail;
    o.crowds = g.crowds;
    return o;
}

inline fx::EffectsOptions effects_options(const GraphicsSettings& g) {
    fx::EffectsOptions o;
    o.motion_blur = g.motion_blur;
    o.particles = g.particles;
    o.flares = g.light_glow;
    o.light_streaks = g.light_streaks;
    o.low_detail = g.world_detail < 2;
    return o;
}

// Car Shadow (0x700e7c): 0 off, 1 the blob shadow, 2 with the original high-quality outline shadow.
inline int car_shadow_level(const GraphicsSettings& g) {
    return std::clamp(g.car_shadow, 0, 2);
}

// Car Geometry Detail (0x700eb4): on starts at LOD A, off at LOD B. RenderFrame 0x40a580 sets [0x734608] and
// [0x73460c] to 1 and CarRenderInfo::Render 0x56dc30 starts from there; the original still steps down with distance.
inline int car_detail_lod(const GraphicsSettings& g) {
    return g.car_geometry ? 0 : 1;
}

}  // namespace nfsu::app
