#pragma once
// Shared HUD quad/layout types and the renderer-specific draw entry point.
#include <cstdint>
#include <string>
#include <vector>

#include "frontend/feng_renderer.h"
#include "frontend/font.h"
#include "gfx/gfx_device.h"

namespace nfsu::hud::detail {

struct Vertex {
    float x, y, z, rhw;
    uint32_t color;
    float u, v;
};

struct Quad {
    GfxTexture* texture = nullptr;
    Vertex v[4];
    float depth = 0;
    int order = 0;
    int sequence = 0;
};

struct CachedGlyph {
    float x0, y0, x1, y1;
    float u0, v0, u1, v1;
};

struct StringLayout {
    std::u16string text;
    const frontend::Font* font = nullptr;
    GfxTexture* texture = nullptr;
    float sx = 0, sy = 0;
    int justification = 0;
    int leading = 0;
    std::vector<CachedGlyph> glyphs;
    bool valid = false;
};

}  // namespace nfsu::hud::detail
