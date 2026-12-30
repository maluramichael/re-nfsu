#pragma once
// Lichtschein (Flares) an Autolichtern und Lampen wie Speed.exe, ohne D3D.
// Kette (Caliko06 docs/flare_re.md, hier am Disassemblat nachgeprüft):
//   CarRenderInfo::DrawLampFlares 0x56d8d0 / LampFlares_Draw 0x544f30 -> LampFlare_ProjectAndFade 0x5447c0
//   -> je Lage LampFlare_DrawLayer 0x5443f0 -> Viereck 0x40be70 -> Renderqueue 0x40c300 (Weltmatrix 0x78bcb0 =
//   Einheit).
// Je Licht:
//   Abstand: d² = |Licht - Auge|², Ausblenden 1 bis 32000, linear auf 0 bis 40000, darüber nichts
//            (0x6b6350/54; mode 1 cube map of the car paint 3900/4000 0x6b6360/64, mode 2 road reflection
//            0x6b6358/5c).
//   Ausrichtung f = dot(Lichtachse, Richtung zum Auge); einseitig max(f, 0), mit Flag-Bit 0 |f| (0x544b80..).
//   Mode 1 never reads the axis (0x544a01 leaves it at zero), so f = 0.
//   k = Ansichtstiefe / Brennweite in Pixeln ([Ansicht+0xc] = (Breite/2) / tan(fov/2), 0x40dd00).
// Je Lage (0x5443f0):
//   x = min(1, f^Exponent * Stärke); a = a0 + (a1 - a0) x; a <= 0 -> nichts.
//   halbe Kante = a * clamp(k, kmin, kmax) * 1.5 (0x6b633c; im Modus 2 ohne 1.5).
//   Mitte = Licht + Zug * (Richtung zum Auge); Farbe = c0 + (c1 - c0) x, Alpha zusätzlich mal Ausblendung,
//   jeder Kanal höchstens 255 (0x6f41a4), Ecken oben links (Mitte - rechts + oben, uv 0,0) im Uhrzeigersinn.
// Gezeichnet mit dem Welt-Effekt (Textur * Farbe * 2), Tiefentest an, Tiefe schreiben aus (durchsichtige
// Textur, RenderQueue_BindMaterial 0x40f3d0): eine Wand vor dem Licht verdeckt den Schein. Eine eigene
// Sichtbarkeitsprüfung (Occlusion Query, Lesen der Tiefe) gibt es im PC-Spiel nicht.
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"
#include "fx/particle_system.h"

namespace nfsu::fx {

// Eine Lage (0x3c Byte, Tabelle ab 0x6f3ef8).
struct FlareLayer {
    float alpha0, alpha1;  // +0x00/+0x04: Größe/Deckkraft bei x = 0 bzw. 1
    float color0[4];       // +0x08: RGBA bei x = 0
    float color1[4];       // +0x18: RGBA bei x = 1
    float exponent;        // +0x28
    float pull;            // +0x2c: Mitte so viele Meter zum Auge hin
    float k_min, k_max;    // +0x30/+0x34
    int32_t texture;       // +0x38: Index in [0x72fa14] (Hashes 0x6f3ee8)
};
extern const std::array<FlareLayer, 9> kFlareLayers;

// Typ -> bis zu zwei Lagen (Tabelle 0x6f4150, je zwei Zeiger, 0 = keine). -1 = keine Lage.
struct FlareType {
    int first, second;
};
extern const std::array<FlareType, 10> kFlareTypes;

// Texturen der Lagen (0x6f3ee8, aufgelöst von 0x544790 mit Texture_FindByHash): HEADLIGHTFLAREINNER,
// HEADLIGHTFLAREOUTER, HEADLIGHTGLOW (Namen per bStringHash; alle drei im TPK von Global/GLOBALB.BUN).
extern const std::array<uint32_t, 3> kFlareTextureHashes;

// Ein Licht in Weltkoordinaten.
struct FlareLight {
    Vec3 position;
    Vec3 direction{1, 0, 0};  // Lichtachse (Marker-Zeile 2, 0x56cc40)
    int type = 0;             // 0 Scheinwerfer, 1 Bremslicht (0x56cc40), Lampen aus den Streckendaten
    bool two_sided = false;   // Flag-Bit 0 (Record +0xe)
    float intensity = 1;
};

struct FlareView {
    Vec3 eye;
    Vec3 right, up;          // Spalten 0 und 1 der Blickmatrix (0x544b40..)
    Vec3 forward;            // Blickrichtung (für die Tiefe)
    float focal_pixels = 1;  // (Breite / 2) / tan(waagrechtes fov / 2) = proj._11 * Breite / 2
    int mode = 0;            // 0 player view and rear view mirror, 1 cube map of the car paint, 2 road reflection
};

// Ein Viereck einer Lage; Ecken wie ParticleVertex (xyz, Farbe ARGB, uv).
struct FlareQuad {
    int texture = 0;
    std::array<ParticleVertex, 4> corners{};
};

// Ausblendung über den quadrierten Abstand (0x544ae0..0x544b2a). < 0: nicht zeichnen.
float flare_distance_fade(float distance_squared, int mode);

// LampFlare_ProjectAndFade 0x5447c0 + LampFlare_DrawLayer 0x5443f0 für ein Licht.
void build_flare(const FlareLight& light, const FlareView& view, std::vector<FlareQuad>& out);

// Lichter eines Autos aus seinen Markern (CarRenderInfo 0x56cc40): LEFT/RIGHT_HEADLIGHT und 0x7a5bcf69 -> Typ 0,
// LEFT/RIGHT_BRAKELIGHT und 0xa2a2fc7c -> Typ 1; Position = Marker-Zeile 3, Achse = Marker-Zeile 2 (Autoraum).
struct CarLightMarker {
    uint32_t hash = 0;
    int type = 0;
    Vec3 position, direction;
};
// Stärken wie 0x56d8d0: Scheinwerfer 1.0 (0x6b5d9c), Rücklicht 0.7 (0x6b5da0), beim Bremsen +1.0 bzw.
// bei Bremswert > 0.05 (0x6b5db0) +16 * Bremswert (0x6b5dac), alles auf höchstens 1 begrenzt.
// Verkehrsautos (Typ 3): Scheinwerfer-Basis 0, Rücklicht 0.85 (0x6b5da4). Steht das Licht an
// (Car::LightsOnForDraw 0x5693b0; für Typ 3 immer 1), kommen auf die Scheinwerfer 1.0 dazu (0x6cc7bc),
// also ebenfalls 1.0 nach dem Begrenzen.
float car_light_intensity(int type, float brake, bool traffic, bool lights_on = true);
bool is_car_light(uint32_t marker_hash, int* type);

// 0x545180 with the radius 3 m: about how many pixels a car takes in the picture. 0 = behind the camera.
int car_size_in_pixels(const FlareView& view, Vec3 car);
// 0x56d96d..0x56d991: a car below 4 pixels shows no lights. Split screen (0x736498 == 3) counts 0.7 of the size.
bool car_lights_in_reach(const FlareView& view, Vec3 car, bool split_screen);

// The head and tail lights of a car that are broken. The original knows no such rule, see "Broken lamps" in
// docs/module-effects.md.
struct BrokenLamps {
    bool head_left = false, head_right = false, tail_left = false, tail_right = false;
    bool has(uint32_t marker_hash) const;
};

// A light of a car in world coordinates. world: rows forward, left, up, position.
FlareLight place_car_light(const CarLightMarker& marker, const Mat4& world, float intensity);
// The same for the road reflection (mode 2). Without ground_z the light is mirrored at the plane of the car (0x56dbcb),
// with it at the ground below the light (0x544894).
FlareLight mirror_car_light(const CarLightMarker& marker, const Mat4& world, float intensity,
                            std::optional<float> ground_z);

// Straßenlampen einer Strecke: Chunk 0x135102 (LampFlareRecords, 0x50 Byte je Eintrag, Daten ab der 16-Byte-Grenze)
// im Container 0x80135100 von Tracks/TRACKB<id>.lzc (nicht in STREAML1RA.BUN). Felder wie die Autolichter aus
// 0x56cc40: +0x8 Namenshash, +0xc an (Byte), +0xd Typ (Strecke 1001: alle 425 Typ 9 = Lage 0x6f40d8), +0xe Flags,
// +0x10 Position, +0x1c Bodenhöhe-Zwischenspeicher (999.0 = noch nicht gesucht, nur für die Spiegelung, 0x544860),
// +0x20 Lichtachse (bei Laternen (0, 0, -1)), ab +0x2c Name ("EF_StreetlightAtoE_35"). Nur Einträge mit +0xc != 0
// (0x5447c0 prüft param_2+0xc). Gezeichnet mit Stärke 1.0 (0x544e90 übergibt 0x3f800000).
std::vector<FlareLight> load_lamp_flares(const ChunkFile& track_file);

}  // namespace nfsu::fx
