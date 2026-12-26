#include "scene/rear_view.h"

#include "gfx/native_render.h"
#include "gfx/texture_cache.h"

namespace nfsu {
namespace {

constexpr uint32_t kFrameHash = 0x0000dbd4;  // string_hash("RVM"), 0x408610
constexpr uint32_t kMaskHash = 0xcf29d0df;   // string_hash("RVM_MASK")

// HUD pass 0x409eff..0x409f6a, 640 x 480: x 440 is the left edge of the target (u = 0), so the picture is mirrored.
constexpr float kLeft = 200, kTop = 15, kRight = 440, kBottom = 95;

struct Quad {
    float x0, y0, x1, y1;
    uint32_t color;
    bool flipped;
};

gfx::SpriteVertex sprite_vertex(float x, float y, uint32_t color, float u, float v) {
    return gfx::SpriteVertex{x, y, 0, 1, color, u, v};
}

void native_draw_quad(gfx::SpriteRenderer& sprite, render::Texture* texture, const Quad& q) {
    const float u0 = q.flipped ? 1.0f : 0.0f, u1 = 1.0f - u0;
    const gfx::SpriteVertex v[4] = {
        sprite_vertex(q.x0, q.y0, q.color, u0, 0), sprite_vertex(q.x1, q.y0, q.color, u1, 0),
        sprite_vertex(q.x1, q.y1, q.color, u1, 1), sprite_vertex(q.x0, q.y1, q.color, u0, 1)};
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    sprite.draw(texture, sampler, v, 4, render::PrimitiveTopology::TriangleFan);
}

}  // namespace

bool RearViewMirror::ensure_target(GfxDevice* d) {
    if (texture_) return true;
    if (failed_) return false;
    render::TextureDesc cd;
    cd.width = uint32_t(kRearViewWidth);
    cd.height = uint32_t(kRearViewHeight);
    cd.mip_levels = 1;
    cd.format = render::Format::RGBA8;
    cd.render_target = true;
    texture_ = d->create_texture(cd);
    render::TextureDesc dd;
    dd.width = uint32_t(kRearViewWidth);
    dd.height = uint32_t(kRearViewHeight);
    dd.mip_levels = 1;
    dd.format = render::Format::Depth24Stencil8;
    dd.render_target = true;
    depth_ = d->create_texture(dd);
    if (!texture_ || !depth_) {
        failed_ = true;
        release_device_resources();
        return false;
    }
    target_ = d->create_render_target(texture_.get(), 0, depth_.get());
    if (!target_) {
        failed_ = true;
        release_device_resources();
        return false;
    }
    return true;
}

bool RearViewMirror::begin(GfxDevice* d) {
    if (!ensure_target(d)) return false;
    saved_ = d->save_state();
    saved_valid_ = true;
    d->set_render_target(target_.get());
    d->set_viewport({0, 0, kRearViewWidth, kRearViewHeight});
    d->clear(true, true, true, 0xff000000, 1.0, 0);
    return true;
}

void RearViewMirror::finish(GfxDevice* d, const TextureCache& textures) {
    if (!frame_sprite_) frame_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    if (!mask_sprite_)
        mask_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, false, gfx::SpriteMode::Modulate2x,
                                                             render::ColorMask{false, false, false, true});
    const Quad whole = {0, 0, float(kRearViewWidth), float(kRearViewHeight), 0xffffffffu, false};
    if (textures.contains(kFrameHash)) native_draw_quad(*frame_sprite_, textures.find(kFrameHash), whole);
    if (textures.contains(kMaskHash)) native_draw_quad(*mask_sprite_, textures.find(kMaskHash), whole);
    if (saved_valid_) d->restore_state(saved_);
    saved_valid_ = false;
}

void RearViewMirror::composite(GfxDevice* d, const ScreenRect& ui) const {
    if (!texture_) return;
    if (!composite_sprite_)
        composite_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    const float sx = ui.w / kVirtualWidth, sy = ui.h / kVirtualHeight;
    const render::StateSnapshot saved = d->save_state();
    native_draw_quad(*composite_sprite_, texture_.get(),
                     {ui.x + kLeft * sx - 0.5f, ui.y + kTop * sy - 0.5f, ui.x + kRight * sx - 0.5f,
                      ui.y + kBottom * sy - 0.5f, 0x80808080u, true});
    d->restore_state(saved);
}

void RearViewMirror::release_device_resources() {
    target_.reset();
    depth_.reset();
    texture_.reset();
    frame_sprite_.reset();
    mask_sprite_.reset();
    composite_sprite_.reset();
    saved_valid_ = false;
}

}  // namespace nfsu
