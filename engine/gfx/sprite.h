#pragma once
// Quads in screen coordinates with a vertex colour and one texture, as the original draws them with the fixed function
// (XYZRHW vertices): menus, HUD, border, track map and movies.
#include <cstdint>
#include <memory>

#include "render/device.h"

namespace nfsu::gfx {

struct SpriteVertex {
    float x, y, z, rhw;
    uint32_t color;  // 0xAARRGGBB like D3DCOLOR, uploaded as normalized BGRA bytes
    float u, v;
};

struct SpriteList {
    const SpriteVertex* vertices = nullptr;
    uint32_t count = 0;
    render::PrimitiveTopology topology = render::PrimitiveTopology::TriangleList;
};

enum class SpriteMode : int { Modulate = 0, Modulate2x = 1, Texture = 2 };

class SpriteRenderer {
public:
    // blend: alpha blending SRCALPHA/INVSRCALPHA.
    SpriteRenderer(render::Device& device, bool blend, SpriteMode mode, render::ColorMask color_mask = {});

    void draw(render::Texture* texture, const render::SamplerDesc& sampler, const SpriteList& list);

private:
    render::Device& device_;
    std::unique_ptr<render::Program> program_;
    std::unique_ptr<render::Pipeline> pipeline_;
    std::unique_ptr<render::Buffer> params_;
    render::VertexLayout layout_;
};

}  // namespace nfsu::gfx
