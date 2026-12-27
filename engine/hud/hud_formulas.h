#pragma once
// Reine Rechnungen der Rennanzeige, ohne Grafik, je Funktion mit Originaladresse (Speed.exe 1.4).
// Konstanten aus dem Speicherabbild der eigenen Installation gelesen (Datei-Offset = Adresse - 0x400000).
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace nfsu::hud {

// _ftol_nocw 0x674898: fistp und anschließende Korrektur zur Null hin, also Abschneiden.
int32_t ftol(double v);

// Angle16_Sin 0x564b10: Winkel in 1/65536 Umdrehung, Taylorreihe bis x^9 nach Faltung auf -pi/2..pi/2
// (Schritt 0x6cc980 = 2 pi / 65536, Grenzen 0x6cca40 pi/2, 0x6cca90 3 pi/2, Koeffizienten 0x6cca80..0x6cca8c).
float angle16_sin(uint16_t angle);
inline float angle16_cos(uint16_t angle) {
    return angle16_sin(uint16_t(angle + 0x4000));
}
// bDegreesToAngle16 / FEngSetRotationZ 0x4f6a70: Grad * 0x6cca50 (pi/180) * 0x6cca4c (10430.378).
int32_t degrees_to_angle16(float degrees);

// CalcAngleForRPM 0x4a0ea0: Nadelwinkel in Grad für die Drehzahl. Anteil = clamp(rpm / max_rpm, 0, 1),
// Bereich nach Skalenende: >= 10000 (0x6cc94c): 45..225, >= 9000 (0x6cc940): 50..210, sonst 44..215
// (0x6cc950 / 0x6cc80c). Über 360 wird 360 abgezogen, unter 0 gilt 360 - Winkel.
float tach_needle_degrees(float rpm, float max_rpm);

// TurboMeter::CalcNeedleAngle 0x4a1460 mit den Grenzen aus HudTach-Einzelspieler (30, 219):
// (boost + 1) * 0.5 * (219 - 30) + 30, gefaltet wie oben.
float turbo_needle_degrees(float boost, float from = 30.0f, float to = 219.0f);

// HudTach_PickFaceHashes 0x432a30: Texturen von Zifferblatt (3rdPersonTach) und rotem Bereich (Redline).
// bStringHash von "3RDPERSON_" + "<n>LINES" bzw. "<n>RED". red_hash 0, wo das Original nichts setzt
// (8500LINES mit Rot unter 6500).
struct TachFaces {
    std::string lines;
    std::string red;
};
TachFaces tach_faces(float max_rpm, float redline_rpm);

// Gangzeichen aus der Tabelle 0x6fb7b0 (Paare Spielgang, Zeichen): -1 'A', 0 'R', 1 'N', 2..8 '1'..'7', sonst 'X'.
// game_gear ist die Zählung des Spiels (car+0x3d8); unsere Zählung (-1 R, 0 N, 1..) ist game_gear - 1.
char gear_char(int game_gear);
inline int game_gear_from(int our_gear) {
    return our_gear + 1;
}

// Tachoanzeige "%3d" (0x6c740c): |v| * 3.6 (0x6ccadc, km/h) oder * 2.237 (0x6cc9f0, mph), abgeschnitten.
int32_t speed_display(float speed_mps, bool metric);

// Schaltlicht (HudTach::Update 0x4a0f50 ab 0x4a1194): sichtbar, wenn rpm > shift_rpm - 0.95 (0x6fff58) *
// Schaltfenster (physics/drag_shift, Tabelle 0x6fff60) und der Spieler im Schaltmodus 1 oder 3 ist.
bool shift_light_on(float rpm, float shift_rpm, int shift_class, int game_gear, bool shift_mode);

// Sprachtext für "st"/"nd"/"rd"/"th" (HudPosition::Update 0x4a01a0): Platz 10 -> 0xbcdd9448, sonst
// Tabelle 0x6ee6f8[Platz % 10]. Ersatz bei fehlendem Text: 0xc01a6f63.
uint32_t position_suffix_hash(int position);
constexpr uint32_t kMissingTextHash = 0xc01a6f63;

// FormatRaceTime 0x586580 mit Time_TicksToClockParts 0x5864f0 und BuildTimeString 0x586090,
// Zeitstil 0x6ee6f0 = 2 (Doppelpunkte). flags: Bit 0 Minus, Bit 1 Plus, Bit 2 Nullen statt Striche.
// Leer (0 oder 0x7fffffff): Vorlage allein, z. B. "--:--:--" (Bit 2: "00:00:00").
std::string format_race_time(int32_t ticks, uint32_t flags);
constexpr uint32_t kTimePlus = 2;
constexpr uint32_t kTimeZeros = 4;

// NitrousGauge::SetStageAvailability 0x4a64b0: colour of the six bars for total seconds in the tank when full and left
// seconds in it. Bar 6 empties last; bars[0] is NOS_bar_6_1. Only the alpha of base changes.
std::array<uint32_t, 6> nitro_bar_colors(uint32_t base, float total, float left);

// Which racers the leaderboard shows (0x4a3aa0): the leader, then those next to the player, in order of place.
// player: index by place. At most rows entries.
std::vector<int> leaderboard_order(int player, int racers, int rows);

// Race::GetCountdownNumberToDisplay 0x434d10: 0 nichts, 3/2/1, 4 = "GO" (Label 0x2b9adc01).
// TimedMessage::GetPhaseProgress 0x434dd0: Anteil 0..1 innerhalb der aktuellen Ziffer.
// since_countdown / since_start: Uhr minus Rennen +8 bzw. +4 in Ticks, < 0 = nicht gesetzt.
int countdown_number(int32_t since_countdown, int32_t since_start, float step_seconds);
float countdown_progress(int32_t since_countdown, int32_t since_start, float step_seconds);
// HudTimedMessage::Update 0x4a8000: Alpha = ftol(255 * sin(0x4000 - ftol(p * -5898240) / 360)),
// also cos(90 Grad * p); Größe = 2 (0x6b6b70) * p + 1.
int32_t countdown_alpha(float progress);
float countdown_scale(float progress);
constexpr uint32_t kCountdownGoLabel = 0x2b9adc01;

// Hermite-Glättung 0x5919d0 (Wert und Geschwindigkeit, Ziel, Schritt t): für die Kartendrehung.
void hermite_follow(float& value, float& velocity, float target, float t);

}  // namespace nfsu::hud
