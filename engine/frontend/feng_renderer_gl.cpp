#include "frontend/feng_renderer.h"

#include "gfx/native_render.h"
#include "gfx/native_sprite.h"

namespace nfsu::frontend {

void FengRenderer::draw_items(const std::vector<detail::DrawItem>& items, const ScreenRect& screen) {
    using detail::Quad;
    using detail::Vertex;
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, true, gfx::SpriteMode::Modulate);
    const render::Viewport vp = device_->viewport();
    const int clip_x = int((std::max)(screen.x, float(vp.x)));
    const int clip_y = int((std::max)(screen.y, float(vp.y)));
    const int clip_x1 = int((std::min)(screen.x + screen.w, float(vp.x + vp.width)));
    const int clip_y1 = int((std::min)(screen.y + screen.h, float(vp.y + vp.height)));
    device_->set_scissor(clip_x, clip_y, clip_x1 - clip_x, clip_y1 - clip_y);
    device_->set_scissor_enabled(true);
    std::vector<gfx::SpriteVertex> batch;
    GfxTexture* batch_texture = nullptr;
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    auto to_sprite = [](const Vertex& v) { return gfx::SpriteVertex{v.x, v.y, v.z, v.rhw, v.color, v.u, v.v}; };
    auto flush = [&]() {
        if (batch.empty()) return;
        sprite_->draw(batch_texture, sampler, batch.data(), uint32_t(batch.size()));
        batch.clear();
    };
    for (const detail::DrawItem& item : items) {
        for (const Quad& q : item.quads) {
            if (q.texture != batch_texture) {
                flush();
                batch_texture = q.texture;
            }
            batch.insert(batch.end(), {to_sprite(q.v[0]), to_sprite(q.v[1]), to_sprite(q.v[2]), to_sprite(q.v[0]),
                                       to_sprite(q.v[2]), to_sprite(q.v[3])});
        }
    }
    flush();
    device_->set_scissor_enabled(false);
}

}  // namespace nfsu::frontend
