#pragma once
// Partikel-Definitionen (Chunk 0x35021 ParticleEmitterDef, Version 4, 0x220 Byte je Eintrag) wie Particle_Load
// 0x402820 sie in die Liste [0x78e974] hängt und die Textur über den Hash +0xc auflöst.
// Fundort in der Installation: Global/GLOBALB.BUN (90 Einträge, Chunk bei Dateioffset 0x203480); STREAML1RA.BUN und
// INGAMEB.BUN enthalten keinen 0x35021/0x35020 (Rohsuche nach der Chunk-ID). Die Texturen (SMOKE_CS, SFX_FIREB ...)
// liegen im TPK von Global/INGAMEB.BUN.
//
// Feldbedeutungen aus den Lesern: Ausstoß ParticleEmitter_Update 0x402d30, Bewegung Particles_UpdateSystem 0x403a60,
// Zeichnen Particles_DrawSystem 0x404110 (Belege je Feld unten). Die Kurven +0x100 und +0x140 sind fertige
// Polynome (Zeilen t^3, t^2, t, 1), die das Spiel nur mit (t^3, t^2, t, 1) multipliziert (0x404475, 0x4044ca);
// die Stützstellen +0x90..+0xfc liest kein Code im Spiel, sie stehen nur zur Kontrolle da.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu::fx {

// Position list of a car with its exhaust markers (car+0x62c, CarRenderInfo 0x56a130).
constexpr int kExhaustList = 10;

struct ParticleEmitterDef {
    std::string name;           // +0x180 (64 Byte), z. B. "XETT_RoadSk_SmkA"
    std::string texture_name;   // +0x1c0
    std::string group;          // +0x1f0, Effektgruppe: Oberflächen-Emitter (XETT_ROAD_SK) oder CARFX_NITRO usw.
    uint32_t key = 0;           // +0x08 = bStringHash(name), Schlüssel für ParticleEmitter_Bind 0x402b40
    uint32_t texture_hash = 0;  // +0x0c, Particle_Load 0x402820 -> Texture_FindByHash
    uint32_t group_hash = 0;    // bStringHash(group), zum Nachschlagen (im Spiel über die Emitterlisten)

    // Bytes +0x18..+0x1f
    uint8_t direction_mode = 0;  // +0x18: 0 Kegel um die Hochachse des Emitters, sonst Kurs 360° + Neigung (0x4030e4)
    uint8_t atlas_u_bits = 0;    // +0x19: Spalten = 1 << Wert (0x403d36, 0x404361)
    uint8_t atlas_v_bits = 0;    // +0x1a: Zeilen = 1 << Wert
    uint8_t anim_rate = 0;       // +0x1b: Bilder je Sekunde, 0 = steht (0x403d50: 1024 / Wert Ticks je Bild)
    uint8_t random_frame = 0;    // +0x1c: Startbild zufällig (0x402f68)
    uint8_t random_spin = 0;     // +0x1d: Drehsinn zufällig, Bit 0 des Winkels (0x403789); beim Zeichnen ungenutzt
    uint8_t follow_owner = 0;    // +0x1e: Partikel bewegt sich mit dem Besitzer mit (0x403f87, 0x4036df)
    uint8_t unused_1f = 0;       // +0x1f

    // Ein/Aus-Takt eines Weltemitters (0x403a60 Zustand 0/1, 0x402bd0): an = +0x20/+0x24, aus = +0x28/+0x2c.
    float on_time = 0, on_time_var = 0, off_time = 0, off_time_var = 0;

    float rate = 0, rate_var = 0;        // +0x30/+0x34: Partikel je Sekunde (bei Autoeffekten je Stärke 1)
    float life = 0, life_var = 0;        // +0x38/+0x3c: Lebensdauer s
    float speed = 0, speed_var = 0;      // +0x40/+0x44: Anfangstempo m/s
    float rotation_range = 0;            // +0x48: Startwinkel-Bereich in Grad (0x402fc6, *182.04 -> 16-Bit-Winkel)
    float spread = 0;                    // +0x4c: Streuwinkel in Grad
    float inherit = 0, inherit_var = 0;  // +0x50/+0x54: Anteil der Emittergeschwindigkeit
    int32_t position_kind = 0;           // +0x58: Markerliste am Auto (CarEmitterPosition, 0x569a00 +0x62c)
    Vec3 offset;                         // +0x60: Mitte des Ausstoßquaders (Emitterraum)
    Vec3 box;                            // +0x70: Kantenlängen des Quaders
    float range = 0;                     // +0x80: nur ausstoßen, wenn ein Betrachter näher ist (0x402d54)
    float gravity = 0;                   // +0x84: m/s² nach unten (0x403d7b, negativ = steigt)
    float drag = 0;                      // +0x88: quadratischer Widerstand je Achse (0x403f14)

    std::array<float, 4> key_times{};    // +0x90 (nur Kontrolle)
    std::array<float, 16> color_keys{};  // +0xa0 RGBA x 4 (nur Kontrolle)
    std::array<float, 4> size_keys{};    // +0xe0 (nur Kontrolle)
    std::array<float, 4> spin_keys{};    // +0xf0 Grad/s (nur Kontrolle; Spalte 1 der Größenkurve ist das * 182.04)

    Mat4 color_curve;  // +0x100: (t^3, t^2, t, 1) * M = RGBA 0..255
    Mat4 size_curve;   // +0x140: Spalte 0 = Kantenlänge in m (Hälfte als Ecke, 0x4044dd), Spalte 1 Drehrate

    float frame_count() const { return float((1 << atlas_u_bits) * (1 << atlas_v_bits)); }
};

// Liest alle Definitionen einer Chunk-Datei (Chunk 0x35021, Daten ab der 16-Byte-Ausrichtung, Version 4 an +8,
// Anzahl an +0xc, Einträge ab +0x10; Particle_Load 0x402820). Andere Versionen werden übersprungen wie im Spiel.
std::vector<ParticleEmitterDef> load_particle_defs(const ChunkFile& file);

// Kurvenauswertung wie 0x404475: (t^3, t^2, t, 1) * M (Zeilenvektor).
std::array<float, 4> evaluate_curve(const Mat4& m, float t);

}  // namespace nfsu::fx
