#include "gfx/border_fill.h"

#include <cmath>
#include <vector>

#include "core/log.h"
#include "gfx/border_fill_detail.h"
#include "gfx/color.h"
#include "gfx/draw_helpers.h"
#include "gfx/sprite.h"
#include "platform/os.h"

namespace nfsu {
using detail::kBorderDarken;
using detail::kBorderMidH;
using detail::kBorderMidW;
using detail::kBorderSmallH;
using detail::kBorderSmallW;
namespace {
using Vertex = gfx::SpriteVertex;
}  // namespace

namespace {

render::Texture* create_color_target(render::Device* device, uint32_t w, uint32_t h) {
    render::TextureDesc desc;
    desc.width = w;
    desc.height = h;
    desc.format = render::Format::BGRX8;
    desc.render_target = true;
    auto tex = device->create_texture(desc);
    return tex.release();
}

}  // namespace

BorderFill::BorderFill(GfxDevice* device) : device_(device) {}

BorderFill::~BorderFill() = default;

void BorderFill::release_targets() {
    mid_rt_.reset();
    small_rt_.reset();
    mid_.reset();
    small_.reset();
    sprite_.reset();
}

bool BorderFill::create_targets() {
    mid_.reset(create_color_target(device_, kBorderMidW, kBorderMidH));
    small_.reset(create_color_target(device_, kBorderSmallW, kBorderSmallH));
    if (!mid_ || !small_) {
        release_targets();
        return false;
    }
    mid_rt_ = device_->create_render_target(mid_.get());
    small_rt_ = device_->create_render_target(small_.get());
    if (!mid_rt_ || !small_rt_) {
        release_targets();
        return false;
    }
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, false, gfx::SpriteMode::Modulate);
    return true;
}

void BorderFill::draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur) {
    const std::vector<RECT> rects = detail::border_fill_strips(inner, screen_w, screen_h);
    if (rects.empty()) return;
    const render::StateSnapshot saved = device_->save_state();
    device_->set_render_target(device_->back_buffer_target());
    device_->set_viewport({0, 0, screen_w, screen_h});

    if (blur && !failed_ && !small_ && !create_targets()) {
        failed_ = true;
        log_line("Ränder: Render-Targets nicht anlegbar, schwarz statt unscharf");
    }
    if (!blur || failed_) {
        device_->set_scissor_enabled(true);
        for (const RECT& r : rects) {
            device_->set_scissor(r.left, r.top, r.right - r.left, r.bottom - r.top);
            device_->clear(render::ClearPlanes::Color, color_xrgb(0, 0, 0));
        }
        device_->restore_state(saved);
        return;
    }
    // Sichtbarer Teil der Oberfläche -> 160x120 -> 32x24, je linear gefiltert.
    RECT src = {LONG(std::lround(inner.x)), LONG(std::lround(inner.y)), LONG(std::lround(inner.x + inner.w)),
                LONG(std::lround(inner.y + inner.h))};
    if (src.left < 0) src.left = 0;
    if (src.top < 0) src.top = 0;
    if (src.right > screen_w) src.right = screen_w;
    if (src.bottom > screen_h) src.bottom = screen_h;
    const render::SamplerDesc linear = gfx::clamp_sampler(render::Filter::Linear);
    device_->set_scissor_enabled(false);
    device_->copy_scaled(device_->back_buffer_target(),
                         {int(src.left), int(src.top), int(src.right - src.left), int(src.bottom - src.top)},
                         mid_rt_.get());
    device_->copy_scaled(mid_rt_.get(), {0, 0, int(kBorderMidW), int(kBorderMidH)}, small_rt_.get());
    for (const RECT& r : rects) {
        auto vert = [&](LONG x, LONG y) {
            return Vertex{float(x) - 0.5f,           float(y) - 0.5f, 0, 1, kBorderDarken, float(x) / float(screen_w),
                          float(y) / float(screen_h)};
        };
        const Vertex quad[4] = {vert(r.left, r.top), vert(r.right, r.top), vert(r.right, r.bottom),
                                vert(r.left, r.bottom)};
        sprite_->draw(small_.get(), linear, {quad, 4, render::PrimitiveTopology::TriangleFan});
    }
    device_->restore_state(saved);
}
}  // namespace nfsu
