#pragma once
#include <cstdint>
#include <string>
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
    bool alpha_test = false;                  // +0x55 == 1: ALPHATESTENABLE, ALPHAREF 0xaa (0x40f436..0x40f441)
    TextureBlend blend = TextureBlend::None;  // +0x56
    // UV-Verschiebung (0x40f590..0x40f681, 0x40ec20, 0x40ec90; Formel in scene/world_effects.h texture_scroll):
    uint8_t scroll = 0;           // +0x52: 0 keine, 3 feste Verschiebung, 2 in Stufen, sonst gleitend
    int16_t scroll_step = 0;      // +0x58: Stufenlänge in 1/256 s (Art 2)
    int16_t scroll_speed_u = 0;   // +0x5a: 32768 = eine Texturbreite je Sekunde
    int16_t scroll_speed_v = 0;   // +0x5c
    int16_t scroll_static_u = 0;  // +0x5e: Art 3, mal -1/32768
    int16_t scroll_static_v = 0;  // +0x60
};

// Alle Texturrecords einer Datei (auch ohne Pixeldaten).
std::vector<TextureMaterial> load_texture_materials(const ChunkFile& file);

// Texturanimation (Chunk 0xb0300100 in den STREAM-Dateien; Satz 0x30300102 je 0x34 Byte, Bilder 0x30300103 je
// 16 Byte). Satz: +0x00 Name, +0x18 Hash, +0x1c Bildzahl, +0x20 Bilder je Sekunde, +0x24 Zeitquelle (1 = zweiter
// Zähler [0x6f0888], sonst [0x6f08a0], beide in 1/60 s), +0x28.. Laufzeitfelder. Bild: +0x00 Texturhash.
// TexAnim::Update 0x545ea0 dreht die Texturen aller Bilder eines Satzes reihum (siehe texture_anim_frame).
struct TextureAnimation {
    std::string name;
    uint32_t hash = 0;
    int frames_per_second = 0;
    int clock = 0;
    std::vector<uint32_t> frames;  // Texturhashes in Reihenfolge
};
std::vector<TextureAnimation> load_texture_animations(const ChunkFile& file);

}  // namespace nfsu
