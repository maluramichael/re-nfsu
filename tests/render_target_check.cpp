#include "render_target_check.h"

#include <memory>

#include "check.h"
#include "gfx/device.h"
#include "render/device.h"

namespace nfsu::test {

void render_target_sets_viewport(const Device& d) {
    render::TextureDesc desc;
    desc.width = 160;
    desc.height = 120;
    desc.mip_levels = 1;
    desc.format = render::Format::BGRA8;
    desc.render_target = true;
    const std::unique_ptr<render::Texture> half = d.get()->create_texture(desc);
    const std::unique_ptr<render::RenderTarget> target = half ? d.get()->create_render_target(half.get()) : nullptr;
    if (!half || !target) {
        check(false, "half size render target");
        return;
    }
    d.get()->set_viewport({10, 20, 200, 100});
    d.get()->set_render_target(target.get());
    const render::Viewport vp = d.get()->viewport();
    check(vp.x == 0 && vp.y == 0 && vp.width == 160 && vp.height == 120, "viewport is the whole new target");
}

}  // namespace nfsu::test
