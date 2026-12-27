#pragma once
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/feng_renderer_detail.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "gfx/gfx_device.h"
#include "gfx/viewport.h"

namespace nfsu {
class TextureCache;
namespace gfx {
#if !NFSU_D3D9
class SpriteRenderer;
#endif
}  // namespace gfx
}  // namespace nfsu

namespace nfsu::frontend {

// Was der Renderer zum Auflösen von Ressourcen braucht: Texturen nach Hash, Schriften, Sprachtexte.
struct FengAssets {
    const TextureCache* textures = nullptr;
    const std::vector<Font>* fonts = nullptr;
    const LanguageTable* language = nullptr;
};

// Text, den ein String-Objekt zeigt: Code-Text, sonst Sprachtext zu 'SH', sonst 'St' aus dem Paket.
std::u16string object_text(const FengObject& object, const ObjectState& state, const LanguageTable* language);

// Box around the text of a string object as it is drawn, in the space of the object (before PackagePlayer::world).
// Nothing for an empty text or an unknown font.
struct TextBox {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};
std::optional<TextBox> text_box(const PackagePlayer& player, int object, const std::vector<Font>* fonts,
                                const LanguageTable* language);

// Zeichnet ein abgespieltes FEng-Paket als 2D-Vierecke (XYZRHW). Virtueller Schirm 640 x 480 mit Ursprung in
// der Mitte, gestreckt auf den Bildpuffer.
// Reihenfolge: nach Tiefe (z der Weltlage), größte zuerst; FEng sortiert nach Tiefe (FUN_004f5d80,
// Radixsort FUN_004f16d0), die Richtung ist am Bild abgeleitet (Hintergrund MenuScreen z = 119 liegt hinten).
class FengRenderer {
public:
    explicit FengRenderer(GfxDevice* device);
#if !NFSU_D3D9
    ~FengRenderer();
    FengRenderer(const FengRenderer&) = delete;
    FengRenderer& operator=(const FengRenderer&) = delete;
    FengRenderer(FengRenderer&&) = delete;
    FengRenderer& operator=(FengRenderer&&) = delete;
#endif

    void draw(const PackagePlayer& player, const FengAssets& assets, const ScreenRect& screen);
    // A single picture with its top left corner at (x, y) of the menu screen (origin in the middle).
    void draw_image(GfxTexture* texture, float x, float y, float width, float height, const ScreenRect& screen);

private:
    void draw_items(const std::vector<detail::DrawItem>& items, const ScreenRect& screen);

    GfxDevice* device_;
#if !NFSU_D3D9
    std::unique_ptr<gfx::SpriteRenderer> sprite_;
#endif
};

}  // namespace nfsu::frontend
