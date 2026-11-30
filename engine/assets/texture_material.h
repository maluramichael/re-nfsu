#pragma once
#include <cstdint>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

// Mischart einer Textur (Texturrecord +0x56), ausgewertet von RenderQueue_BindMaterial 0x40f3d0:
// 1 = SRCALPHA/INVSRCALPHA, 2 = SRCALPHA/ONE (additiv, Neon und Lichter), jeder andere Wert ungleich 0
// wie 1. Gemischte Flächen schreiben keine Tiefe (ZWRITE 0 außer im Auto-Effekt).
enum class TextureBlend : uint8_t { None, Alpha, Additive };

// Zeichenzustand, den das Spiel aus dem Texturrecord (TPK 0x33310004, 0x7c Byte) nimmt.
// Belegt: 0x40f3d0 bekommt den Record selbst (+0 zeigt nach TexturePack_FixEntries 0x545900 auf den
// GPU-Eintrag mit der D3D-Textur bei +0x18) und liest +0x55, +0x56, +0x52.
// Gegenprobe an STREAML1RA (1.416 Texturen): +0x55 = 1 bei Zäunen, Ästen, Fahnen (ORG_*, ARC_FENCE_*),
// +0x56 = 1 bei Blumen und Drähten, +0x56 = 2 bei Neon und beleuchteten Fenstern (SGN_*_NEON, *_LIT).
struct TextureMaterial {
    uint32_t hash = 0;
    bool alpha_test = false;  // +0x55 == 1: ALPHATESTENABLE, ALPHAREF 0xaa (0x40f436..0x40f441)
    TextureBlend blend = TextureBlend::None;  // +0x56
    uint8_t scroll = 0;       // +0x52 UV-Verschiebung (3 = feste Offsets +0x5e/+0x60), noch nicht umgesetzt
};

// Alle Texturrecords einer Datei (auch ohne Pixeldaten).
std::vector<TextureMaterial> load_texture_materials(const ChunkFile& file);

}  // namespace nfsu
