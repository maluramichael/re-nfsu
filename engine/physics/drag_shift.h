#pragma once
// Regeln des Antriebs im Drag ohne Zustand: Schaltfenster, Schaltgüte, Schaltmeldung, Schaltlicht, Motorhitze.
// Spezifikation und Herkunft: docs/module-drag.md. Benutzt von physics/vehicle (DriveTrain, Engine) und hud/.
#include <cstdint>

namespace nfsu::drag {

// Schaltfenster W in U/min für Leistungsklasse 0 (schnellste) bis 3 und Gang im Spielmaß (1 = Leerlauf beim Start,
// 2 = erster Gang ...), shift_rpm = Hochschaltdrehzahl up_rpm[Gang] (0x46d1c0).
// ABWEICHUNG, eigene Näherung: Das Spiel liest W aus der Exe-Tabelle 0x6fff60 (Klasse x Gang), mal DriveTrain+0xd8.
// Hier nach Freigabe die Tabelle einsetzen, die Signatur reicht dafür (shift_rpm entfällt dann).
float shift_window(int perf_class, int game_gear, float shift_rpm);

// 0x46e940: Güte q beim Hochschalten. window ist W mal Fensterfaktor (+0xd8).
// 1.0 knapp über der Schaltdrehzahl, 0.85 gut, 0.5 früh, 0 viel zu früh, -1 zu spät.
float shift_quality(float rpm, float shift_rpm, float window);

// HudTachDrag 0x4a4a50: Meldung nach einem Hochschalten. Werte sind die Sprachtext-Hashes.
constexpr uint32_t kPerfectShiftLabel = 0x0598b065;  // "Perfect Shift!"
constexpr uint32_t kGoodShiftLabel = 0x27d2dd45;     // "Good Shift!"
constexpr uint32_t kShortShiftLabel = 0x2303d76c;    // "Short Shift!"
constexpr uint32_t kOverRevLabel = 0x27d75cd8;       // "Over Rev!"
uint32_t shift_message(float quality);
inline bool perfect_shift(float quality) {
    return quality > 0.5f;
}  // UpdateLapCounts 0x433d45

// Schaltlicht von HudTachDrag 0x4a4a50: unter u - 0.475 W - 1500 Grundfarbe, bis u - 0.475 W Anlauf (blau),
// bis u + 0.05 W grün, darüber rot. Sichtbar ab u - 0.95 W.
enum class ShiftLight { Base, Approach, Shift, TooLate };
ShiftLight shift_light(float rpm, float shift_rpm, float window);
inline bool shift_light_visible(float rpm, float shift_rpm, float window) {
    return rpm > shift_rpm - 0.95f * window;
}

// Motorhitze, Engine::Update 0x46ca90 (nur Drag).
struct EngineHeat {
    float heat = 0;       // Engine+0x8c, 0..1 (Totalschaden: 1.5)
    float clock = 0;      // +0x90: Zeit der letzten Rechnung in s
    float hot_since = 0;  // +0x98: Beginn der Zeit über 0.95
    bool blown = false;   // +0x94: Motorschaden
};
// hold: Rennen läuft noch nicht oder erster Gang mit guter Startgüte, dann steht die Hitzeuhr.
void update_heat(EngineHeat& h, float now, float rpm, float redline_rpm, bool hold);
// Engine::ComputeTorque 0x46cff0: Faktor auf den Antriebsteil des Motormoments (1 bis h = 0.7).
float heat_torque_scale(float heat);

// Gasfaktor nach dem Einkuppeln, DriveTrain::Update 0x46db60 Ende: 1 + (0.5 - t) / 0.5 * q * 2, t seit dem Start.
float boost_scale(float quality, float seconds);
constexpr float kBoostSeconds = 0.5f;  // 0x6b71fc

}  // namespace nfsu::drag
