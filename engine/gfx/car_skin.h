#pragma once
// Lackhaut <AUTO>_SKIN1: liegt in keinem Paket, das Spiel setzt sie zur Laufzeit auf der CPU zusammen
// (CompositeSkin 0x5a9ce0, Mischschleife 0x5a8a50 für 32-Bit-Häute, 0x5a8e90 für 8-Bit-Häute).
//  1. Grundfarbe des Lackteils (Slot 30): (GLOSS << 24) | (BLUE << 16) | (GREEN << 8) | RED aus den Attributen
//     (0x5a9d46..0x5a9da9, Namen an 0x6c3ce0, 0x6c7a28, 0x6c7a30, 0x6c7a38), in 0x5a8a50 auf ARGB umsortiert.
//     Das Alpha der Haut ist damit GLOSS, in car.efx die Spiegelmaske.
//  2. Ebenen: 0 Haube/Spoiler (GetHoodSpoilerHash 0x5a9930), 1..4 Vinyls (Slots 31..34), 5 Türlinie
//     (GetDoorLineHash 0x5a96b0: _DOORLINE, _DOORLINE_KIT, _DOORLINE_WIDEBODY). Je Ebene eine Textur und eine Maske
//     (Hash der Textur mit "_MASK" weitergehasht, String 0x6b7e14); fehlt eine davon, entfällt die Ebene.
//     Vinyls mit REMAP sind Farbauszüge: R, G und B jedes Pixels sind die Anteile dreier Farben (0x5a8d04..0x5a8d60).
//  3. Je Pixel: Maske (unteres Byte) >= 0x80 ersetzt durch die Ebene, 1..0x7f mischt mit m / 128 (0x5a8d71..0x5a8de2,
//     Faktor [0x6cc7cc]), 0 lässt stehen.
// Ohne D3D, testbar.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/texture_pack.h"

namespace nfsu {

struct SkinLayer {
    const TextureImage* image = nullptr;
    const TextureImage* mask = nullptr;
    bool remap = false;                 // Farbauszug (Vinyls mit REMAP)
    std::array<uint32_t, 3> colours{};  // ARGB je Anteil R, G, B, nur mit remap
};

// ARGB-Wert der Grundfarbe aus den Attributen des Lackteils (Bytes 0..255).
uint32_t car_paint_argb(uint32_t red, uint32_t green, uint32_t blue, uint32_t gloss);

// Setzt eine Haut der Größe width x height mit mip_count Stufen zusammen (A8R8G8B8). Ebenen, deren Textur oder Maske
// nicht A8R8G8B8 in genau dieser Größe ist, werden übersprungen und in skipped gezählt.
TextureImage composite_car_skin(const std::string& name, uint32_t paint_argb, const std::vector<SkinLayer>& layers,
                                uint16_t width, uint16_t height, uint8_t mip_count, size_t* skipped = nullptr);

// Teilefarben (Motor, Spoiler, Bremse, Endrohr; Slots 37..40): Die Haut hat dafür vier kleine Blöcke, die in der
// Vorlage DUMMY_SKIN1 die Zauberfarben 0xbfff0000, 0xbf00ff00, 0xbf0000ff, 0xbfff00ff tragen. Dorthin schreibt das
// Spiel die vier Farben (0x5a8a50: Plätze beim ersten Mal aus der Vorlage gelesen). Hier auch in die Mip-Stufen,
// damit die Blöcke aus der Ferne ihre Farbe behalten. colours = ARGB je Block.
void paint_skin_blocks(TextureImage& skin, const TextureImage& pattern, const std::array<uint32_t, 4>& colours);

// Felgenfarbe (CompositeWheel 0x5aa800, 0x5aa510): je Pixel von der Radtextur zur Radtextur mal Farbe, Anteil = oberes
// Halbbyte der Maske / 15; Alpha bleibt. Textur und Maske A8R8G8B8 in gleicher Größe, sonst bleibt das Bild leer.
TextureImage composite_wheel_texture(const std::string& name, const TextureImage& wheel, const TextureImage& mask,
                                     uint32_t colour_argb);

}  // namespace nfsu
