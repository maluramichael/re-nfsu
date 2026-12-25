#pragma once
#include <memory>

#include "frontend/feng_renderer.h"
#include "gfx/gfx_device.h"
#include "gfx/viewport.h"
#include "hud/hud_screen.h"

namespace nfsu::hud {

// Zeichnet ein HudScreen als 2D-Vierecke (XYZRHW) auf dem virtuellen 640 x 480-Schirm, gestreckt auf den
// Bildpuffer. Gleiche Regeln wie frontend::FengRenderer (Tiefensortierung FUN_004f5d80, Bilder um die Position
// zentriert 0x4f6d10, Schrift FUN_004f4790), aber mit den Überschreibungen von HudScreen.
// Hud::RenderPass 0x409cd0 schaltet vorher Z-Test und Z-Schreiben aus (Renderzustände 7 und 14 = 0).
class HudRenderer {
public:
#if NFSU_D3D9
    explicit HudRenderer(GfxDevice* device) : device_(device) {}
#else
    explicit HudRenderer(GfxDevice* device);
    ~HudRenderer();
#endif
    void draw(const HudScreen& screen, const frontend::FengAssets& assets, const ScreenRect& area);

private:
    GfxDevice* device_;
#if !NFSU_D3D9
    struct Scratch;
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
    std::unique_ptr<Scratch> scratch_;
#endif
};

}  // namespace nfsu::hud
