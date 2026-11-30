#pragma once
// Regeln der Weltdarstellung von Speed.exe ohne D3D: Effektwahl je Mesh, Spiegelansicht, Scheinwerfer-Projektor,
// UV-Verschiebung, Texturanimation und Lampen-Flares. Alles hier ist aus dem Dekompilat bzw. der Disassembly des
// Speicherabbilds nachgebaut (Adressen an jeder Funktion); scene/city.cpp setzt es mit D3D und den Shadern
// shaders/world*.hlsl um. Die Tests (tests/test_world_effects.cpp) prüfen die Formeln gegen Konstanten des Abbilds.
#include <array>
#include <cstdint>

#include "assets/texture_material.h"
#include "core/math.h"

namespace nfsu {

// Grafikoptionen, die die Weltdarstellung lesen (Block 0x700e70.., gesetzt von GraphicsQuality_Set 0x410ed0).
// Standard ist Stufe 3 (alles an), wie GraphicsQuality_AutoDetect 0x410a00 auf einem schnellen Rechner wählt.
struct WorldRenderOptions {
    int headlights = 1;         // [0x700e80] HEADLIGHTS: Stufe 2 und 3 = 1
    int road_reflection = 2;    // [0x700e90] ROADREFLECTION: 0 aus, 1 Welt, 2 Welt und Autos (Stufe 2, 3)
    int light_glow = 1;         // [0x700ea0] LIGHTGLOW: Lampen-Flares, jede Stufe 1
    int texture_animation = 1;  // [0x700ea4] Texturanimation 0x545ea0 und UV-Verschiebung 0x40f3d0, jede Stufe 1
};

// Die sieben Effektplätze (0x71abb8 + k * 0xe0), Dateinamen aus der Tabelle 0x7010c0 (Zeichenketten ab 0x7014e0).
enum class WorldEffect : uint8_t {
    World = 0,             // world.efx
    Headlight = 1,         // worldheadlight.efx
    Reflect = 2,           // worldreflect.efx
    HeadlightReflect = 3,  // worldheadlightreflect.efx
    Bone = 4,              // worldbone.efx
    Car = 5,               // car.efx
    Filter = 6,            // filter.efx
};

// Mesh_FixupGroups 0x40c890: Effektplatz aus den Mesh-Flags (MeshHeader +0xc) über die Tabelle 0x701440
// (je 12 Byte Maske, Platz, 0; erste passende Zeile gewinnt): 0x01 -> 4, 0x40 -> 2, 0x80 -> 5, sonst 0.
WorldEffect mesh_effect(uint32_t mesh_flags);

// Solid_QueueGroups 0x40c910: Umleitung des Platzes beim Einreihen über eine von drei Tabellen mit 7 Zeigern
// (aus dem Abbild gelesen): Platzierung im Scheinwerferkegel (Flag 0x200 aus 0x409090) und Scheinwerfer an:
// ohne Spiegelung 0x706818 (0 -> 1, 2 -> 1), mit Spiegelung 0x706798 (0 -> 1, 2 -> 3). Sonst ohne Spiegelung
// 0x706898 (2 -> 0), mit Spiegelung keine Umleitung.
WorldEffect remap_effect(WorldEffect slot, bool in_headlight, const WorldRenderOptions& options);

// Ansichtsflags der Straßenspiegelung (Ansicht 4 bei 0x7405e0, im Abbild 0x7405d0): 0x408f00 ruft 0x53e290 mit
// eax = 0x800 (0x40903b), dort kommen 0x10, Fahrtrichtung (0x08 vorwärts, 0x04 rückwärts) und wegen 0x800 noch
// 0x40 dazu. Ansichtstyp 4 ist keine Spieleransicht (kein 0x02). Vorwärts: 0x858.
namespace view_flag {
constexpr uint32_t MirrorBelow = 0x40;   // nur Platzierungen mit 0x40 (Spiegelkopien, gespiegelte Welt)
constexpr uint32_t Reflection = 0x800;   // Straßenspiegelung: Detailstufe 4, Matrix +0x28 negiert
constexpr uint32_t Mirror = 0x1000;      // Rückspiegel, Autospiegelung: Detailstufe 5, Flag 0x20
}  // namespace view_flag
uint32_t reflection_view_flags(bool reverse);

// Section__DrawPlacement 0x445ec0, Stufenwahl je Ansicht: Größe <= 1 nichts; Ansichten mit 0x800 nur Stufe 4
// (Schwelle +0x20, Solid +0x34), mit 0x1000 nur Stufe 5 (+0x22, +0x38), sonst die erste Stufe 0..3.
// Danach der Qualitätsmodus [0x736128] (RenderFrame 0x40a580: 2 bei [0x700eb0] 0/1, 0 bei 2/3; Stufe 3 = 0):
// Modus 2 ersetzt Stufe 0 durch die nächste vorhandene 1..3. Rückgabe -1 = nichts zeichnen.
int choose_lod_for_view(uint32_t view_flags, const int16_t min_size[6], const bool present[6], int size,
                        int quality_mode = 0);

// 0x445ec0: in Ansichten mit 0x800 wird das Matrixelement +0x28 (Zeile 2, Spalte 2: z-Anteil der lokalen
// z-Achse) negiert, das Modell klappt um seinen Ursprung nach unten. Weltkoordinaten-Stücke (0x200) bleiben.
Mat4 reflected_placement_matrix(const Mat4& world);

// --- Kamera des Spiels -------------------------------------------------------------------------------------

// 0x40b780: Blickmatrix T(-Auge) * R (D3DXMatrixMultiply-Reihenfolge belegt bei 0x40b8ed), R spaltenweise
// s = normalize(f x oben) (rechts), u = normalize(f x s) (unten, die Projektion negiert y), f = normalize(Ziel - Auge).
Mat4 game_look_at(Vec3 eye, Vec3 target, Vec3 up);

// BuildProjection 0x40dd00: Winkel in 16-Bit-Einheiten (65536 = Vollkreis, sin/cos über 0x564b10).
//   halb_h = ftol(fov * h_streckung * 0.5), halb_v = ftol(fov * verhältnis * 0.5)
//   m00 = cot(halb_h), m11 = -cot(halb_v), m22 = q = fern / (fern - nah), m23 = 1, m32 = -q * nah, m33 = 0.
// Verhältnis = Höhe / Breite des Ziels; Spieleransichten (Typ 1, 2, 4, 5) mal 1.1 / 0.9090909 und
// h_streckung 1.1, Typ 8 und 9 fest 0.6002401 (0x6cccf0).
// Rohform für den Ansichtsraum des Spiels (y unten, game_look_at). Die Spieleransicht mit y oben baut
// scene/camera_view game_projection aus denselben Winkeln.
Mat4 game_projection_ydown(uint16_t fov, float aspect, float h_stretch, float near_z, float far_z);

// Der Scheinwerfer des Spielerautos als Ansicht 8 (0x740760; Kamera 0x78ccd0, gebaut von 0x40a140 im Rennen):
//   Auge = Position + 0.0 * vorn + 0.75 * oben (0x6b7c98, 0x6b7c9c), Richtung = normalize(vorn - (0, 0, 0.1))
//   (0x6b7ca8), Blick über 0x40b780 mit oben (0, 0, 1). nah 1.0 (0x6b7c94), fern 100 (0x702c90),
//   Öffnung ftol(2.5 (0x6b7cac) * 10430.378 (0x6cca4c)) = 26075 Einheiten, Verhältnis 0.6002401 (Typ 8).
// car_world: Zeilen vorn, links, oben, Position (Vehicle::world_matrix; im Spiel Auto +0x90/+0xa0/+0xb0, +0x50).
struct HeadlightProjector {
    Vec3 eye;
    Vec3 direction;
    Mat4 view;
    Mat4 projection;
    Mat4 view_projection;  // Ansicht +0x80
};
HeadlightProjector headlight_projector(const Mat4& car_world);

// Effect_SetObjectParams 0x4100a0: HeadlightWVP = Welt * VP(Ansicht 8) * S mit S = Translation (0.5, 0.5, 0)
// (Disassembly 0x4100c0..0x410138: Einheitsmatrix, Zeile 3 = (0.5, 0.5, 0, 1)).
Mat4 headlight_texture_matrix(const Mat4& world, const Mat4& headlight_view_projection);

// HeadlightColor (0.8, 0.8, 0.9, 0) aus 0x7010ac..0x7010b4, nur gelesen von 0x4100a0.
constexpr float kHeadlightColor[4] = {0.8f, 0.8f, 0.9f, 0.0f};

// RampTexture_Create 0x40e560: 64 x 1 A8R8G8B8, Texel 0..32 = 0, 33..48 = 0xffffffff,
// 49..62 = 0xefefefef .. 0x1f1f1f1f in Schritten von 0x10, 63 = 0. Gelesen bei u = w * 0.005 + 0.5.
std::array<uint32_t, 64> headlight_ramp_texels();

// --- Texturen über die Zeit ---------------------------------------------------------------------------------

struct UvOffset {
    float u = 0, v = 0;
};

// RenderQueue_BindMaterial 0x40f3d0 mit 0x40ec20/0x40ec90 (nur Plätze 0 und 1, nur bei [0x700ea4]):
//   t = Zähler [0x73ad24] * 0.00025 (0x6cca38), der Zähler startet bei 4000 (0x41f7da), also Sekunden.
//   Art +0x52: 0 nichts; 3 fest u = +0x5e * -1/32768, v = +0x60 * -1/32768 (0x6ccba0);
//   sonst (Art 2 zuerst t = ftol(t / (+0x58 / 256))) u = frac(t * +0x5a / 32768), v = frac(t * +0x5c / 32768),
//   frac(x) = x - ftol(x) (abschneiden, nicht abrunden).
UvOffset texture_scroll(const TextureMaterial& material, float seconds);

// TexAnim::Update 0x545ea0: Bild = ftol(Bilder je Sekunde (+0x20) * t) % Anzahl (+0x1c), t = Zähler / 60
// (0x6cc7b0); Eintrag i zeigt danach die Textur von Eintrag (i + Bild) % Anzahl.
int texture_anim_frame(int frames_per_second, int frame_count, float seconds);

// --- Lampen-Flares ------------------------------------------------------------------------------------------

// Flare-Beschreibung, 0x3c Byte, Tabelle 0x6f4150 (je Typ zwei Zeiger). Lampen haben Typ 9: 0x6f40d8.
struct FlareDescriptor {
    float size0, size1;     // +0x00, +0x04: Größe bei x = 0 und x = 1
    float color0[4];        // +0x08..+0x14: RGBA bei x = 0 (0..255)
    float color1[4];        // +0x18..+0x24: RGBA bei x = 1
    float exponent;         // +0x28
    float pull;             // +0x2c: Mitte so viele Meter zur Kamera gezogen
    float k_min, k_max;     // +0x30, +0x34: Grenzen von Tiefe / Brennweite
    int texture;            // +0x38: Index in 0x72fa14 (0x544790 löst 0x6f3ee8.. auf)
};
// Beschreibungen für einen Typ (nullptr, wenn der Platz leer ist). Werte aus dem Abbild.
const FlareDescriptor* flare_descriptor(int type, int layer);
// Texturhashes der Flare-Texturen (0x6f3ee8: HEADLIGHTFLAREINNER, HEADLIGHTFLAREOUTER, HEADLIGHTGLOW).
constexpr uint32_t kFlareTextureHashes[3] = {0x8868656f, 0x88d8e8a2, 0x3394fe62};

// Ein gezeichnetes Flare-Viereck (0x5443f0 baut es und gibt es über 0x40c300 als Fächer aus 2 Dreiecken mit
// world.efx, Einheitsmatrix 0x78bcc0 und dem Mischzustand des Texturrecords aus).
struct FlareQuad {
    Vec3 corner[4];       // c - R + U, c + R + U, c + R - U, c - R - U
    float uv[4][2];       // (0,0), (1,0), (1,1), (0,1)
    uint32_t argb = 0;    // D3DCOLOR; 0x40c300 legt die Bytes R, G, B, A als A<<24 | R<<16 | G<<8 | B ab
    uint32_t texture_hash = 0;
};

// Eine Ansicht für Flares (Kameraobjekt: Position +0x40, Achsen aus der Blickmatrix).
struct FlareView {
    Vec3 eye;
    Vec3 right, up;          // Spalten 0 und 1 der Blickmatrix (0x5447c0 liest [cam+0], +0x10, +0x20 usw.)
    Vec3 forward;            // Spalte 2: Tiefe = z im Ansichtsraum (0x540990 nach 0x540ae0)
    Mat4 view_projection;    // Punkt im Sichtkörper (0x40dc60)
    float focal = 0;         // Ansicht +0xc: halbe Bildbreite / tan(halber Öffnungswinkel) (0x40dcb0)
};

// Eingangsdaten eines Lampen-Flares (0x50-Byte-Record, siehe assets/scenery_flares.h).
struct LampFlareInput {
    Vec3 position;
    Vec3 direction;
    int type = 0;
    int16_t flags = 0;      // Bit 0: Ausrichtung beidseitig (|dot|)
    float mirror_z = 0;     // +0x1c: gespiegelte Höhe für die Straßenspiegelung
    bool has_mirror = false;
};

// LampFlare_ProjectAndFade 0x5447c0 + 0x5443f0 für einen Record. mode 0 = normale Ansicht, 2 = Straßenspiegelung
// (Mitte auf mirror_z, ohne Faktor 1.5, z-Anteile von R und U mal 10 aus 0x6f3df4). Hängt bis zu zwei Vierecke
// (zwei Lagen des Typs) an out an und liefert ihre Zahl.
//   Abstand: d2 = |Auge - Lampe|^2; über 40000 nichts, über 32000 linear ausgeblendet (0x6b6350/54, Modus 2
//   0x6b6358/5c). Ausrichtung a = dot(normalize(Auge - Lampe), Richtung), < 0 -> 0 (oder |a| bei Bit 0).
//   x = min(1, a^exp * Stärke), Größe = lerp(size0, size1, x), <= 0 nichts. k = clamp(z / F, kmin, kmax).
//   halbe Kante = Größe * k (* 1.5 aus 0x6b633c außer Modus 2). Farbe lerp, Alpha mal Ausblendung, je
//   Kanal höchstens 255 (0x6f41a4), mit ftol in Bytes.
int lamp_flare_quads(const LampFlareInput& lamp, const FlareView& view, int mode, float intensity, FlareQuad out[2]);

// Wird die gespiegelte Höhe gebraucht? 0x5447c0 beim ersten Zeichnen: Boden g unter der Lampe; ist
// |g - z| >= 0.05 (0x6cc964), dann mirror_z = g - (z - g), sonst keine Spiegelung (9999.0 = 0x461c3c00).
bool lamp_mirror_height(float lamp_z, float ground_z, float& mirror_z);

}  // namespace nfsu
