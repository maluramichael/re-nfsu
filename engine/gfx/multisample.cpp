#include "gfx/multisample.h"

#include <algorithm>

namespace nfsu::gfx {

SceneFormat scene_format(const render::Device& device) {
    constexpr uint32_t kWanted = 4;
    if (device.look() == render::Look::Original) return {};
    const uint32_t plain = std::min(kWanted, device.max_samples(render::Format::BGRA8));
    const uint32_t bright = std::min(kWanted, device.max_samples(render::Format::RGBA16F));
    // Cards of 2004 have one or the other: smooth edges show more than the colour depth.
    if (bright >= plain) return {render::Format::RGBA16F, bright};
    return {render::Format::BGRA8, plain};
}

ColorTarget make_color_target(render::Device& device, const render::TextureDesc& desc, render::Texture* depth) {
    ColorTarget out;
    out.color = device.create_texture(desc);
    if (out.color) out.target = device.create_render_target(out.color.get(), 0, depth);
    return out;
}

void resolve(render::Device& device, render::RenderTarget& from, render::RenderTarget& to) {
    device.copy_scaled(&from, {0, 0, from.width(), from.height()}, &to);
}

}  // namespace nfsu::gfx
