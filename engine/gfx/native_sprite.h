#pragma once
// Reusable screen-space sprite renderer for the native (non-Windows) path: XYZRHW vertices with a BGRA vertex
// color and one texture, matching the fixed-function sprite states used by the UI, HUD, border fill, track map
// and video overlay.
#ifndef _WIN32
#include <cstdint>
#include <memory>

#include "render/device.h"

namespace nfsu::gfx {

struct SpriteVertex {
    float x, y, z, rhw;
    uint32_t color;  // 0xAARRGGBB like D3DCOLOR, uploaded as normalized BGRA bytes
    float u, v;
};

enum class SpriteMode : int { Modulate = 0, Modulate2x = 1, Texture = 2 };

class SpriteRenderer {
public:
    // blend: alpha blending SRCALPHA/INVSRCALPHA.
    SpriteRenderer(render::Device& device, bool blend, SpriteMode mode, render::ColorMask color_mask = {});

    void draw(render::Texture* texture, const render::SamplerDesc& sampler, const SpriteVertex* vertices,
              uint32_t vertex_count, render::PrimitiveTopology topology = render::PrimitiveTopology::TriangleList);

private:
    render::Device& device_;
    std::unique_ptr<render::Program> program_;
    std::unique_ptr<render::Pipeline> pipeline_;
    std::unique_ptr<render::Buffer> params_;
    render::VertexLayout layout_;
};

}  // namespace nfsu::gfx
#endif
