#pragma once
// Shared FEng quad layout and the renderer-specific draw entry point.
#include <cstdint>
#include <vector>

#include "gfx/gfx_device.h"
#include "gfx/viewport.h"

namespace nfsu::frontend::detail {

struct Vertex {
    float x, y, z, rhw;
    uint32_t color;
    float u, v;
};

struct Quad {
    GfxTexture* texture;
    Vertex v[4];  // oben links, oben rechts, unten rechts, unten links
};

struct DrawItem {
    float depth;
    int order;
    std::vector<Quad> quads;
};

}  // namespace nfsu::frontend::detail
