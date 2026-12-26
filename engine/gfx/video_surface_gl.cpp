#include "gfx/video_surface.h"

#include <stdexcept>

#include "gfx/native_render.h"
#include "gfx/native_sprite.h"

namespace nfsu {

VideoSurface::VideoSurface(GfxDevice* device, int width, int height) : device_(device) {
    render::TextureDesc desc;
    desc.width = uint32_t(width);
    desc.height = uint32_t(height);
    desc.mip_levels = 1;
    desc.format = render::Format::BGRX8;
    desc.dynamic = true;
    texture_ = device_->create_texture(desc);
    if (!texture_) throw std::runtime_error("Videotextur nicht anlegbar");
}

bool VideoSurface::lock(uint8_t*& pixels, int& pitch) {
    const render::TextureData data = texture_->lock(0);
    if (!data.bits) return false;
    pixels = static_cast<uint8_t*>(data.bits);
    pitch = data.pitch;
    return true;
}

void VideoSurface::unlock() {
    texture_->unlock(0);
}

void VideoSurface::draw(const ScreenRect& target, float u0) {
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, false, gfx::SpriteMode::Texture);
    // -0,5: Texel- auf Pixelmitten (Direct3D 9).
    const float x0 = target.x - 0.5f, y0 = target.y - 0.5f, x1 = x0 + target.w, y1 = y0 + target.h;
    const uint32_t white = 0xffffffffu;
    const gfx::SpriteVertex quad[4] = {{x0, y0, 0, 1, white, u0, 0},
                                       {x1, y0, 0, 1, white, 1, 0},
                                       {x0, y1, 0, 1, white, u0, 1},
                                       {x1, y1, 0, 1, white, 1, 1}};
    const render::StateSnapshot saved = device_->save_state();
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    sprite_->draw(texture_.get(), sampler, quad, 4, render::PrimitiveTopology::TriangleStrip);
    device_->restore_state(saved);
}

}  // namespace nfsu
