#pragma once
// Ränder um die 4:3-Oberfläche (Menü), wo sie den Bildpuffer nicht füllt: unscharf (abgedunkelte, unscharfe Kopie
// des Bildes) oder schwarz. Eigene Festlegung wie re-sacredgold (docs/module-ui.md dort, "Ränder breiter oder hoher
// Schirme"): das 4:3-Bild verkleinert, linear gefiltert über den ganzen Schirm gestreckt und abgedunkelt.
#include <memory>

#include "gfx/gfx_device.h"
#include "gfx/viewport.h"

namespace nfsu {

namespace gfx {
class SpriteRenderer;
}

class BorderFill {
public:
    explicit BorderFill(GfxDevice* device);
    ~BorderFill();
    BorderFill(const BorderFill&) = delete;
    BorderFill& operator=(const BorderFill&) = delete;
    BorderFill(BorderFill&&) = delete;
    BorderFill& operator=(BorderFill&&) = delete;

    // Nach dem Zeichnen der Oberfläche, vor end_frame: füllt alles außerhalb von inner. Ohne Wirkung, wenn inner
    // den Bildpuffer deckt.
    void draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur);
    // Vor IDirect3DDevice9::Reset (Ziele liegen in D3DPOOL_DEFAULT).
    void release();

private:
    bool create_targets();

    GfxDevice* device_;
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
    std::unique_ptr<render::Texture> mid_, small_;
    std::unique_ptr<render::RenderTarget> mid_rt_, small_rt_;
    bool failed_ = false;
};

}  // namespace nfsu
