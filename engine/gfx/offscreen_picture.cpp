#include "gfx/offscreen_picture.h"

#include <stdexcept>

#include "core/log.h"

namespace nfsu::gfx {

bool OffscreenPicture::ensure(render::Device& device, render::PictureSize wanted, render::PictureSize fallback,
                              const char* name) {
    if (wanted == wanted_) return target_ != nullptr;
    wanted_ = wanted;
    if (make(device, wanted)) return true;
    log_line("%s: no picture of %d x %d", name, wanted.width, wanted.height);
    if (wanted == fallback) return false;
    if (make(device, fallback)) return true;
    log_line("%s: no picture of %d x %d either, going on without", name, fallback.width, fallback.height);
    return false;
}

bool OffscreenPicture::make(render::Device& device, render::PictureSize size) {
    release();
    try {
        color_ = device.create_texture(render::target_desc(size.width, size.height, render::Format::BGRA8));
        depth_ = device.create_texture(render::target_desc(size.width, size.height, render::Format::Depth24Stencil8));
        if (color_ && depth_) target_ = device.create_render_target(color_.get(), 0, depth_.get());
    } catch (const std::runtime_error& e) {  // Direct3D 9 refuses by throwing, OpenGL with an incomplete target
        log_line("%s", e.what());
    }
    if (target_ && target_->complete()) return true;
    release();
    return false;
}

void OffscreenPicture::release() {
    target_.reset();
    depth_.reset();
    color_.reset();
}

}  // namespace nfsu::gfx
