#include "fx/enhanced_picture.h"

#include <stdexcept>

#include "core/log.h"

namespace nfsu::fx {

void EnhancedPicture::create(render::Device& device) {
    const gfx::SceneFormat format = gfx::scene_format(device);
    const int width = device.width(), height = device.height();
    samples_ = {};
    picture_ = {};
    depth_ = device.create_texture(render::target_desc(width, height, render::Format::Depth24Stencil8, format.samples));
    samples_ =
        gfx::make_color_target(device, render::target_desc(width, height, format.color, format.samples), depth_.get());
    picture_ = gfx::make_color_target(device, render::target_desc(width, height, format.color), nullptr);
    if (!glow_) glow_ = std::make_unique<Glow>(device);
}

void EnhancedPicture::begin(render::Device& device, uint32_t argb) {
    if (device.look() == render::Look::Original || failed_) return;
    const render::RenderTarget* have = samples_.target.get();
    if (!have || have->width() != device.width() || have->height() != device.height()) {
        try {
            create(device);
        } catch (const std::exception& e) {
            failed_ = true;
            log_line("Enhanced look: not here (%s)", e.what());
            return;
        }
    }
    device.set_render_target(samples_.target.get());
    device.clear(render::ClearPlanes::ColorDepth, argb);
}

void EnhancedPicture::end(render::Device& device) {
    if (!samples_.target || device.current_target() != samples_.target.get()) return;
    const render::StateSnapshot saved = device.save_state();
    gfx::resolve(device, *samples_.target, *picture_.target);
    render::RenderTarget& back = *device.back_buffer_target();
    glow_->compose(*picture_.color, back, {0, 0, back.width(), back.height()});
    device.restore_state(saved);
    device.set_render_target(device.back_buffer_target());
}

}  // namespace nfsu::fx
