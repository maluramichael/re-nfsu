#pragma once
// Rechenhilfen der Kamera aus Speed.exe: Winkel in 16 Bit (65536 = 360 Grad), stückweise lineare Kurven,
// Rauschen der Fahrbahn. Jede Funktion nennt ihr Vorbild; Konstanten aus dem Abbild
// (Speicherabbild der eigenen Installation, Datei-Offset = Adresse - 0x400000), Werte im Kommentar.
#include <cstddef>
#include <cstdint>

#include "core/math.h"

namespace nfsu::camera {

constexpr float kPi = 3.14159265f;
constexpr float kAngle16ToRad = 2 * kPi / 65536.0f;  // 0x6cc980 = 9.58738e-05
constexpr float kTicksToSeconds = 0.00025f;          // 0x6cca38: Uhr 0x73ad34 zählt 4000 je Sekunde

// _ftol (0x674898): Abschneiden zur Null hin.
inline int ftol(float v) {
    return static_cast<int>(v);
}

// Angle16_Sin 0x564b10: Sinus eines u16-Winkels. Das Original nutzt eine Taylorreihe bis x^9
// (0x6cca8c..0x6cca80) nach Rückfaltung in -pi/2..pi/2; Abweichung zu std::sin unter 1e-6.
float sin16(int angle);
inline float cos16(int angle) {
    return sin16(angle + 0x4000);
}
// sin(a) / sin(a + 0x4000), so wie SetDesired 0x48ba48 und BuildProjection 0x40de9d den Tangens bilden.
inline float tan16(int angle) {
    return sin16(angle) / cos16(angle);
}

// Atan2ToAngle16 0x564db0: Winkel von (x, y) als s16. Das Original liest eine Arkustangens-Tabelle
// (0x564cd0); hier std::atan2, gerundet auf ganze Einheiten (Tabellenfehler nicht nachgebaut, vermutet < 1).
int16_t atan2_16(float x, float y);

// Stützpunkt einer Kurve: tTable mit (x, y)-Paaren.
struct CurvePoint {
    float x, y;
};

// LinearTable::Lookup 0x583f20: unter dem ersten x der erste y-Wert, ab dem letzten x der letzte,
// dazwischen linear. Liegen zwei x näher als 0x6ccae0 beieinander, die Mitte der y-Werte (0x6cc7dc = 0.5).
float lookup_clamped(const CurvePoint* points, size_t count, float x);

// Kurve 0x574b70 der Kamerastöße: außerhalb [x0, xn) ist der Wert 0, dazwischen linear.
float lookup_zero_outside(const CurvePoint* points, size_t count, float x);

// Oberflächenart des Kollisionspolygons (Zeilenbyte +2, 0x440a40) als Index in die Tabelle 0x6ef2d0
// (Schrittweite 0x94, Namen ab +0: NONE, ROAD, ..., CAR; 29 Einträge).
constexpr int kSurfaceCount = 29;

// Noise2D_Value 0x441d80: Wertrauschen über (x, y) für unebene Fahrbahn. Frequenz +0x18 und Stärke +0x1c der
// Oberfläche, 16 Gitterwerte 0x7009d8, Gitter-Hash (-5*i*j - 3*(i+1)*(j+1)) & 15, bilinear.
// Straßen (0..7) haben Stärke 0, das Rauschen wirkt nur auf Erde, Schotter, Kopfstein, Gras usw.
float surface_noise(int surface, float x, float y);

// Ob die Kamera Polygone dieser Oberfläche bei der Wandprüfung beachtet (Byte +0xd der Tabelle 0x6ef2d0,
// gelesen in 0x4838e0 als 0x6ef2dd[surface * 0x94]): Glas, durchsichtige Wände, Pflanzen, Pfosten, Säulen,
// Gitter, Metall, Maschendraht und Autos werden übergangen.
bool surface_blocks_camera(int surface);

}  // namespace nfsu::camera
