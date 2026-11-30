#pragma once
// Beleuchtung der Autos wie Speed.exe: Kugelflächenfunktionen (HarmonicCoeff[10] in car.efx) aus sieben
// kamerafesten Studiolichtern, dazu LocalEyePos. Reine Rechnung ohne D3D, damit sie gegen Werte aus dem
// Dekompilat testbar ist (tests/test_car_render.cpp).
//
// Ablauf im Spiel je Auto und Bild (CarRenderInfo::Render 0x56dc30):
//   1. CarRender_LitBodyPathB 0x542e40 ohne Automatrix: Lichter in Weltkoordinaten -> Koeffizienten (Welt).
//   2. 0x544390 -> 0x542400: Koeffizienten in Autokoordinaten drehen (0x541c90), 0x542c20: LocalEyePos.
// Quellen: Disassembly des Speicherabbilds (xp-gamefixes dump/2, capstone), Dekompilat Caliko06
// census/ghidra/decomp_0x4a6800_0x54c000.c. Adressen der Laufzeitvariablen nur aus dem Disassembly: Ghidra nennt dort
// für .bss-Variablen teils um 0x10 verschobene Adressen (0x77a920 statt 0x77a910, 0x78ea40 statt 0x78ea30).
#include <array>
#include <cstdint>

#include "core/math.h"

namespace nfsu {

// Zehn Koeffizienten je Farbkanal (r, g, b, Helligkeit), Reihenfolge wie car.efx:
//   c0 + c1 x² + c2 y² + c3 z² + c4 xy + c5 zx + c6 yz + c7 x + c8 y + c9 z
struct HarmonicCoeffs {
    float c[10][4] = {};
};

// SH_AddDirectionalLight 0x5416e0: addiert ein Richtungslicht (dir zeigt zum Licht, Länge 1) mit Farbe * weight.
// Konstanten aus .rdata 0x6cc87c..0x6cc8a4 (0.282095, 0.488603, 1.092548, 0.315392, 0.546274 und die
// Faltungsfaktoren 0.886227, 0.247708, 0.429043, 0.743125, 0.858086, 1.023328). Eigenheit des Originals: der
// yz-Term nimmt 0.429043, xy und zx nehmen 0.858086 (Disassembly 0x541806 gegen 0x5417e6/0x5417f6).
void sh_add_directional_light(HarmonicCoeffs& sh, const float color[4], float weight, Vec3 dir);

// SH_AddDirectionalLightPair 0x541bf0: Licht mit Gewicht [0x6b6344] = 1 aus dir, dazu dasselbe Licht mal
// [0x6cca98] = -0.05 aus -dir.
void sh_add_light_pair(HarmonicCoeffs& sh, const float color[4], Vec3 dir);

// 0x541fc0: skaliert die rgb-Koeffizienten so, dass der größte Kanal (L2-Norm über alle zehn) rgb_norm hat (nur wenn
// normalize_rgb, im Spiel [0x735540]), und den Helligkeitskanal auf alpha_norm (wenn normalize_alpha).
void sh_normalize(HarmonicCoeffs& sh, bool normalize_rgb, float rgb_norm, bool normalize_alpha, float alpha_norm);

// 0x542dc0: 1 / p(x)^4 mit p = 1 + 0.2499987 x + 0.0312576 x² + 0.0025914 x³ + 1.7156e-4 x⁴ + 5.4302e-6 x⁵
// + 6.906e-7 x⁶ (Konstanten 0x6cc864..0x6cc878), Näherung für e^-x.
float sh_light_falloff(float x);

// Wertet die Koeffizienten aus wie der Vertexshader von car.efx (für Tests und Vergleiche).
void sh_evaluate(const HarmonicCoeffs& sh, Vec3 n, float out[4]);

// Dreht Koeffizienten aus der Welt in Autokoordinaten (0x542400 mit 0x541c90). Hier als exakte Drehung des
// quadratischen Polynoms: sh_evaluate(local, n) == sh_evaluate(world, n * Drehung(car_world)).
HarmonicCoeffs sh_to_local(const HarmonicCoeffs& world, const Mat4& car_world);

// Ein Studiolicht der Tabellen 0x6f3e18 (Frontend) und 0x6f3e78 (Rennen), Eintrag 0xc Byte ab Tabelle + 0xc:
// Azimut (Grad), Höhe (Grad), Stärke (0..255, auf r, g und b).
struct StudioLight {
    float azimuth = 0;
    float elevation = 0;
    float intensity = 0;
};

// Welche Tabelle: PathB 0x542e40 vergleicht den Spielzustand [0x77a910] mit 3 (IN_FRONTEND, gameflow.md).
enum class CarLightingScene { FrontEnd, InGame };

// Die sieben Einträge, gelesen aus dem Speicherabbild (Frontend-Zeitpunkt; die Tabellen liegen in .data und könnten
// sich im Rennen ändern, vermutet unverändert). Einträge 3..6 haben Stärke 0.
const std::array<StudioLight, 7>& studio_lights(CarLightingScene scene);

// 0x542360 mit Azimut + 180 und 90 - Höhe (PathB 0x542f10): Winkel auf 16 Bit wie im Spiel ((int)(Grad * 65536) / 360,
// Angle16SinCos 0x564bd0), Ergebnis im Lichtrahmen x = Blickrichtung, y = links, z = oben.
Vec3 studio_light_direction(const StudioLight& light);

// Lichtrahmen [0x78ea30] aus View_BuildMatrices 0x40ad60 (LookAt-Baustein 0x40b780, Oben [0x7064d0] = (0, 0, 1)):
// f = Blickrichtung, s = f x oben, r = f x s. PathB rechnet die Lichtrichtung (x, y, z) als (-y, -z, x) in diesen
// Rahmen und mit seiner Transponierten in die Welt: Welt = x f - y s - z r.
Vec3 light_frame_to_world(Vec3 light_dir, Vec3 camera_forward);

// LocalEyePos 0x542c20: Auge relativ zum Auto in Autokoordinaten, Länge auf [0x6b6348, 0x6b634c] = [2.78, 2.78]
// begrenzt, also immer 2.78 m in Blickrichtung des Auges. w = 1.
Vec3 local_eye_position(const Mat4& car_world, Vec3 eye);
constexpr float kLocalEyeDistance = 2.78f;

struct CarLightRig {
    HarmonicCoeffs harmonic;  // Autokoordinaten
    Vec3 local_eye;           // LocalEyePos.xyz (w = 1)
};

// Kompletter Lichtaufbau für ein Auto. Weltlichter aus dem Lichtbaum (LightTree_Query 0x5413e0, Laternen der Strecke)
// fehlen: es zählen nur die sieben Studiolichter.
CarLightRig build_car_light_rig(const Mat4& car_world, Vec3 camera_eye, Vec3 camera_forward, CarLightingScene scene);

// Nur Schritt 1 (PathB ohne Automatrix): Koeffizienten in Weltkoordinaten.
HarmonicCoeffs studio_harmonics_world(Vec3 camera_forward, CarLightingScene scene);

}  // namespace nfsu
