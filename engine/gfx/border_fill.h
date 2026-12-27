#pragma once
// Ränder um die 4:3-Oberfläche (Menü), wo sie den Bildpuffer nicht füllt: unscharf (abgedunkelte, unscharfe Kopie
// des Bildes) oder schwarz. Eigene Festlegung wie re-sacredgold (docs/module-ui.md dort, "Ränder breiter oder hoher
// Schirme"): das 4:3-Bild verkleinert, linear gefiltert über den ganzen Schirm gestreckt und abgedunkelt.
#include <memory>

#include "gfx/gfx_device.h"
#include "gfx/viewport.h"
#if NFSU_D3D9
#include "gfx/com_ptr.h"
#endif

namespace nfsu {

#if !NFSU_D3D9
namespace gfx {
class SpriteRenderer;
}
#endif

class BorderFill {
public:
    explicit BorderFill(GfxDevice* device);
#if !NFSU_D3D9
    ~BorderFill();
    BorderFill(const BorderFill&) = delete;
    BorderFill& operator=(const BorderFill&) = delete;
    BorderFill(BorderFill&&) = delete;
    BorderFill& operator=(BorderFill&&) = delete;
#endif

    // Nach dem Zeichnen der Oberfläche, vor end_frame: füllt alles außerhalb von inner. Ohne Wirkung, wenn inner
    // den Bildpuffer deckt.
    void draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur);
    // Vor IDirect3DDevice9::Reset (Ziele liegen in D3DPOOL_DEFAULT).
    void release();

private:
#if NFSU_D3D9
    bool create_targets();

    IDirect3DDevice9* device_;
    ComPtr<IDirect3DTexture9> mid_, small_;
    ComPtr<IDirect3DSurface9> mid_surface_, small_surface_;
#else
    bool create_targets();

    GfxDevice* device_;
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
    std::unique_ptr<gfx::SpriteRenderer> copy_;
    std::unique_ptr<render::Texture> white_;
    std::unique_ptr<render::Texture> mid_, small_;
    std::unique_ptr<render::RenderTarget> mid_rt_, small_rt_;
#endif
    bool failed_ = false;
};

}  // namespace nfsu
