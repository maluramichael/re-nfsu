#include "render_target_check.h"

#include "check.h"
#include "gfx/com_ptr.h"
#include "gfx/device.h"
#include "platform/os.h"

namespace nfsu::test {

void render_target_sets_viewport(const Device& d) {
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
