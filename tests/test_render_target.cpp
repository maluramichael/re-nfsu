// SetRenderTarget as in Direct3D 9: the viewport becomes the whole new target. The half size targets of the speed blur
// rely on it; on macOS and Linux the OpenGL path (engine/gfx_gl) has to do the same.
#include "check.h"
#include "core/background.h"
#include "gfx/com_ptr.h"
#include "gfx/device.h"
#include "platform/os.h"
#include "platform/window.h"

namespace nfsu::test {

NFSU_TEST(gfx_render_target_sets_viewport) {
    set_background_mode();
    const bool shown = false;
    const Window w("nfsu test render target", 320, 240, shown);
    const Device d(w.handle(), w.width(), w.height());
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
}

}  // namespace nfsu::test
