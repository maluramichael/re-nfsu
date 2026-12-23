// SetRenderTarget as in Direct3D 9: the viewport becomes the whole new target. The half size targets of the speed blur
// rely on it; the native renderer has to do the same.
#include "check.h"
#include "core/background.h"
#include "gfx/device.h"
#if defined(_WIN32)
#include "gfx/com_ptr.h"
#else
#include "render/device.h"
#endif
#include "platform/os.h"
#include "platform/window.h"

namespace nfsu::test {

NFSU_TEST(gfx_render_target_sets_viewport) {
    set_background_mode();
    const bool shown = false;
    const Window w("nfsu test render target", 320, 240, shown);
    const Device d(w.handle(), w.width(), w.height());
#if defined(_WIN32)
    ComPtr<IDirect3DTexture9> half;
    ComPtr<IDirect3DSurface9> target;
    if (FAILED(d.get()->CreateTexture(160, 120, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, half.put(),
                                      nullptr)) ||
        FAILED(half->GetSurfaceLevel(0, target.put()))) {
        check(false, "half size render target");
        return;
    }
    const D3DVIEWPORT9 window_part = {10, 20, 200, 100, 0.0f, 1.0f};
    d.get()->SetViewport(&window_part);
    d.get()->SetRenderTarget(0, target.get());
    D3DVIEWPORT9 vp{};
    d.get()->GetViewport(&vp);
    check(vp.X == 0 && vp.Y == 0 && vp.Width == 160 && vp.Height == 120, "viewport is the whole new target");
#else
    render::TextureDesc desc;
    desc.width = 160;
    desc.height = 120;
    desc.mip_levels = 1;
    desc.format = render::Format::RGBA8;
    desc.render_target = true;
    std::unique_ptr<render::Texture> half = d.get()->create_texture(desc);
    std::unique_ptr<render::RenderTarget> target = half ? d.get()->create_render_target(half.get()) : nullptr;
    if (!half || !target) {
        check(false, "half size render target");
        return;
    }
    d.get()->set_viewport({10, 20, 200, 100});
    d.get()->set_render_target(target.get());
    const render::Viewport vp = d.get()->viewport();
    check(vp.x == 0 && vp.y == 0 && vp.width == 160 && vp.height == 120, "viewport is the whole new target");
#endif
}

}  // namespace nfsu::test
