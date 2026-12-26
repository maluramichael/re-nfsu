// SetRenderTarget as in Direct3D 9: the viewport becomes the whole new target. The half size targets of the speed blur
// rely on it; the native renderer has to do the same.
#include "check.h"
#include "core/background.h"
#include "gfx/device.h"
#include "platform/os.h"
#include "platform/window.h"
#include "render_target_check.h"

namespace nfsu::test {

NFSU_TEST(gfx_render_target_sets_viewport) {
    set_background_mode();
    const bool shown = false;
    const Window w("nfsu test render target", 320, 240, shown);
    const Device d(w.handle(), w.width(), w.height());
    render_target_sets_viewport(d);
}

}  // namespace nfsu::test
