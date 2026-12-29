#include "scene/rear_view.h"

#include "gfx/draw_helpers.h"
#include "gfx/texture_cache.h"

namespace nfsu {
namespace {

struct Quad {
    float x0, y0, x1, y1;
    uint32_t color;
    bool flipped;
};

void draw_quad(gfx::SpriteRenderer& sprite, render::Texture* texture, const Quad& q) {
    const float u0 = q.flipped ? 1.0f : 0.0f, u1 = 1.0f - u0;
    const gfx::SpriteVertex v[4] = {{q.x0, q.y0, 0, 1, q.color, u0, 0},
                                    {q.x1, q.y0, 0, 1, q.color, u1, 0},
                                    {q.x1, q.y1, 0, 1, q.color, u1, 1},
                                    {q.x0, q.y1, 0, 1, q.color, u0, 1}};
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    sprite.draw(texture, sampler, {v, 4, render::PrimitiveTopology::TriangleFan});
}

}  // namespace

bool RearViewMirror::begin(GfxDevice* d) {
    const render::PictureSize size = render::rear_view_size(d->look(), d->reflections(), {d->width(), d->height()});
    if (!picture_.ensure(*d, size, render::look_size(render::kRearViewSize, d->look()), "Rear view mirror"))
        return false;
    saved_ = d->save_state();
    saved_valid_ = true;
    d->set_render_target(picture_.target());
    d->clear(render::ClearPlanes::All, 0xff000000);
    return true;
}

void RearViewMirror::finish(GfxDevice* d, const TextureCache& textures) {
    if (!frame_sprite_) frame_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    if (!mask_sprite_)
        mask_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, false, gfx::SpriteMode::Modulate2x,
                                                             render::ColorMask{false, false, false, true});
    const Quad whole = {0,           0,    float(picture_.target()->width()), float(picture_.target()->height()),
                        0xffffffffu, false};
    if (textures.contains(kFrameHash)) draw_quad(*frame_sprite_, textures.find(kFrameHash), whole);
    if (textures.contains(kMaskHash)) draw_quad(*mask_sprite_, textures.find(kMaskHash), whole);
    if (saved_valid_) d->restore_state(saved_);
    saved_valid_ = false;
}

void RearViewMirror::composite(GfxDevice* d, const ScreenRect& ui) const {
    if (!picture_.texture()) return;
    if (!composite_sprite_)
        composite_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    const float sx = ui.w / kVirtualWidth, sy = ui.h / kVirtualHeight;
    const render::StateSnapshot saved = d->save_state();
    draw_quad(*composite_sprite_, picture_.texture(),
              {ui.x + kLeft * sx - 0.5f, ui.y + kTop * sy - 0.5f, ui.x + kRight * sx - 0.5f, ui.y + kBottom * sy - 0.5f,
               0x80808080u, true});
    d->restore_state(saved);
}

}  // namespace nfsu
