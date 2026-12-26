#include "hud/hud_renderer.h"

#include "gfx/native_render.h"
#include "gfx/native_sprite.h"

namespace nfsu::hud {

HudRenderer::HudRenderer(GfxDevice* device) : device_(device) {}
HudRenderer::~HudRenderer() = default;

void HudRenderer::draw_quads(const std::vector<detail::Quad>& quads) {
    using detail::Quad;
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, true, gfx::SpriteMode::Modulate);
    std::vector<gfx::SpriteVertex>& batch = scratch_->batch;
    batch.clear();
    GfxTexture* batch_texture = nullptr;
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    auto to_sprite = [](const detail::Vertex& v) { return gfx::SpriteVertex{v.x, v.y, v.z, v.rhw, v.color, v.u, v.v}; };
    auto flush = [&]() {
        if (batch.empty()) return;
        sprite_->draw(batch_texture, sampler, batch.data(), uint32_t(batch.size()));
        batch.clear();
    };
    for (const Quad& q : quads) {
        if (q.texture != batch_texture) {
            flush();
            batch_texture = q.texture;
        }
        batch.insert(batch.end(), {to_sprite(q.v[0]), to_sprite(q.v[1]), to_sprite(q.v[2]), to_sprite(q.v[0]),
                                   to_sprite(q.v[2]), to_sprite(q.v[3])});
    }
    flush();
}

}  // namespace nfsu::hud
