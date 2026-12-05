#pragma once
// Ränder um die 4:3-Oberfläche (Menü), wo sie den Bildpuffer nicht füllt: unscharf (abgedunkelte, unscharfe Kopie
// des Bildes) oder schwarz. Eigene Festlegung wie re-sacredgold (docs/module-ui.md dort, "Ränder breiter oder hoher
// Schirme"): das 4:3-Bild verkleinert, linear gefiltert über den ganzen Schirm gestreckt und abgedunkelt.
#include <d3d9.h>

#include "gfx/com_ptr.h"
#include "gfx/viewport.h"

namespace nfsu {

class BorderFill {
public:
    explicit BorderFill(IDirect3DDevice9* device) : device_(device) {}

    // Nach dem Zeichnen der Oberfläche, vor end_frame: füllt alles außerhalb von inner. Ohne Wirkung, wenn inner
    // den Bildpuffer deckt.
    void draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur);
    // Vor IDirect3DDevice9::Reset (Ziele liegen in D3DPOOL_DEFAULT).
    void release();

private:
    bool create_targets();

    IDirect3DDevice9* device_;
    ComPtr<IDirect3DTexture9> mid_, small_;
    ComPtr<IDirect3DSurface9> mid_surface_, small_surface_;
    bool failed_ = false;
};

}  // namespace nfsu
