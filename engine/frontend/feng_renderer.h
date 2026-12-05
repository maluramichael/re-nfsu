#pragma once
#include <d3d9.h>

#include <string>
#include <vector>

#include "gfx/viewport.h"
#include "frontend/feng_player.h"
#include "frontend/font.h"
#include "frontend/language.h"

namespace nfsu {
class TextureCache;
}

namespace nfsu::frontend {

// Was der Renderer zum Auflösen von Ressourcen braucht: Texturen nach Hash, Schriften, Sprachtexte.
struct FengAssets {
    const TextureCache* textures = nullptr;
    const std::vector<Font>* fonts = nullptr;
    const LanguageTable* language = nullptr;
};

// Text, den ein String-Objekt zeigt: Code-Text, sonst Sprachtext zu 'SH', sonst 'St' aus dem Paket.
std::u16string object_text(const FengObject& object, const ObjectState& state, const LanguageTable* language);

// Zeichnet ein abgespieltes FEng-Paket mit der festen Pipeline von D3D9 als 2D-Vierecke (XYZRHW).
// Virtueller Schirm 640 x 480 mit Ursprung in der Mitte, gestreckt auf den Bildpuffer.
// Reihenfolge: nach Tiefe (z der Weltlage), größte zuerst; FEng sortiert nach Tiefe (FUN_004f5d80,
// Radixsort FUN_004f16d0), die Richtung ist am Bild abgeleitet (Hintergrund MenuScreen z = 119 liegt hinten).
class FengRenderer {
public:
    explicit FengRenderer(IDirect3DDevice9* device);

    void draw(const PackagePlayer& player, const FengAssets& assets, const ScreenRect& screen);

private:
    IDirect3DDevice9* device_;
};

}  // namespace nfsu::frontend
