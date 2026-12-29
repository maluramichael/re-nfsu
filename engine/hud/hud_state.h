#pragma once
// Eingabe der Rennanzeige: alles, was die Widgets des Spiels pro Bild aus Auto, Fahrer und Rennen lesen.
// Feldnamen nach unserer Bedeutung, dahinter die Quelle im Original (Speed.exe 1.4, Ghidra-Dekompilat bei
// Caliko06, census/ghidra). Zeiten wie im Spiel als Ticks zu 1/4000 s (0x6cca38 = 0.00025, Zähler 0x73ad34).
#include <cstdint>
#include <string>
#include <vector>

#include "core/race_time.h"

namespace nfsu::hud {

constexpr int32_t kNoTime = 0;  // Zeitfeld leer (FormatRaceTime 0x586580 prüft 0 und 0x7fffffff)

// Ein Auto für die Karte (TrackMap::Draw 0x58e810 liest car+0x60/+0x64 und den Kurs car+0x3b4).
struct HudMapCar {
    float x = 0, y = 0;     // Weltposition (Meter, Koordinaten der Streckendaten)
    float heading = 0;      // Kurs atan2(y, x) im Bogenmaß
    bool human = false;     // Schleife 1 in 0x58e810 (Spieler, Farbe 0x7313dd) oder 2 (KI, 0x7313e0)
    bool followed = false;  // Auto, dem die Karte folgt (map+0xa8): Farbe 0x7313e9, CAR_MARKERB
    int split_player = 0;   // split screen: 1 or 2, with a colour each on the map (0x7313d4, 0x7313d7)
    float progress = 0;     // 0 at the start, 1 in the finish, for the track line of the drag
};

// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): Felder nach den Anzeigen des Spiels geordnet, eine je Bild
struct HudState {
    // --- Tacho (HudTach::Update 0x4a0f50) ---
    float rpm = 0;               // car+0x3e0
    float idle_rpm = 1000;       // Motor +0x0 (car+0x20 -> +0x1f0)
    float redline_rpm = 7000;    // Motor +0x4: Wahl der roten Skala 0x432a30
    float max_rpm = 8000;        // Motor +0x8: Skalenende (0x4a0ea0) und Wahl des Zifferblatts (0x432a30)
    float speed = 0;             // m/s, |car+0x3d4|
    bool metric = true;          // 0x78a3e5 == 1: km/h (Faktor 3.6), sonst mph (2.237)
    int gear = 0;                // unsere Zählung: -1 rückwärts, 0 Leerlauf, 1.. vorwärts (Spiel: +1, Tabelle 0x6fb7b0)
    bool shift_pending = false;  // car+0x3e8 != 0: Gangziffer blau (0xff0080c0), sonst orange (0xffff8040)
    float shift_up_rpm = 0;      // Schaltdrehzahl des aktuellen Gangs (Fahrer +0x4c -> +0x80 + Gang * 4), 0 = keine
    int shift_class = 0;         // Zeile der Tabelle 0x6fff60 (RideInfo +0x424), 0..3
    bool shift_light_mode = false;  // Spieler +0x23 ist 1 oder 3 (Schaltgetriebe), sonst bleibt das Licht aus
    bool has_turbo = false;         // Turboanzeige (HudTurbo 0x4a13a0, Sichtbarkeit vermutet)
    float turbo_boost = -1;         // Car::GetTurboBoost 0x42a6b0, -1..1

    // --- Nitro (HudNos::Update 0x4a67a0) ---
    float nitro_seconds = 0;  // car+0x3f0 in Sekunden; > 0 zeigt SR_NOS_Text
    float nitro_left = 0;     // seconds still in the tank (0x449f80), colours the bars

    // --- Runden und Zeiten (HudLapCounter 0x4a1820, HudPosition 0x4a01a0) ---
    int laps_done = 0;                     // racer+9, abgeschlossene Runden
    int laps_total = 2;                    // Rennen +0x530
    bool free_run = false;                 // 0x432a10: "/N" off, up to lap 99, no style points
    bool open_route = false;               // 0x78a2fc == 1 (Sprint): "/N" aus, Runde bis 98
    int32_t lap_start_ticks = kNoTime;     // racer+0x24 + 4 * Runde: Rennzeit beim Rundenbeginn
    int32_t best_lap_ticks = kUnsetTicks;  // racer+0x60 + 4 * Runde
    int32_t last_lap_ticks = kNoTime;      // racer+0x38 + 4 * Runde: Zeit der letzten Runde (bei Ziel)
    int32_t time_limit_ticks = kNoTime;    // Time trial: limit 0x78a310, kNoTime = no limit
    int32_t clock_ticks = 0;               // Uhr 0x73ad34 (Ticks seit Rennbeginn genügen)
    int32_t race_ticks = 0;                // Rennzeit, Rennen +0x14
    bool finished = false;                 // racer+0xd

    // --- Split time (HudSplitTime 0x4a1bf0) ---
    int checkpoint = 0;                    // racer+6, highest section reached; a rise is racer+0xe
    int laps_timed = 0;                    // laps with a time, a rise is racer+0xd
    int32_t previous_lap_ticks = kNoTime;  // time of the lap before the last one, 0 = none
    bool has_reference = false;            // more than one racer
    int32_t reference_gap_ticks = 0;       // behind the first (the second when leading), negative = ahead

    // --- Platz ---
    int position = 1;     // racer+0x1c -> +0xa
    int racers = 4;       // Rennen +0x24 minus ausgeschiedene Fahrer (Zustand 3)
    int human_count = 1;  // Summe 0x78a320..0x78a32c ist die Fahrerzahl; 1 blendet den Platz aus (0x42e620)

    // --- Countdown (Race::GetCountdownNumberToDisplay 0x434d10, TimedMessage::GetPhaseProgress 0x434dd0) ---
    int32_t countdown_begin = kNoTime;  // Rennen +8: Uhr beim Countdownstart
    int32_t race_begin = kNoTime;       // Rennen +4: Uhr beim Start
    float countdown_step = 0.9f;        // Rennen +0xc, Sekunden je Ziffer (0x6b79e0 = 0.9, siehe game/race.h)

    // --- Meldungen ---
    bool wrong_way = false;  // Spieler +0x4ac (HudWrongWay::Update 0x4a3c60)
    bool race_over = false;  // Maskenbit 4 (HudRaceOver 0x4a7d60)
    int racer_state = 0;     // racer+0x1c -> +0x10: 3 = ausgeschieden (Text 0xc246a543 "You were knocked out!"),
                             // sonst Label 0x1f98f615 "Race Over"

    // --- Karte (TrackMap::Draw 0x58e810) ---
    std::vector<HudMapCar> cars;
    float camera_heading = 0;     // Blickrichtung der Kamera, atan2(y, x) (0x5910f0 liest die Kamera des Spielers)
    bool has_start_line = false;  // Startlinie Rennen +0x554/+0x558 (START_LINE-Symbol)
    float start_x = 0, start_y = 0;
    float start_heading = 0;  // Fahrtrichtung an der Startlinie, atan2(y, x)
    // --- Drift (HudSpeedTrapDrift 0x4a6f10/0x4a7660, Rangliste 0x4a3420) ---
    bool drift = false;        // Driftrennen: HUD_Drift.fng, Maskenbit 0x80000000
    int drift_multiplier = 1;  // DriftManager+0x18
    int drift_threshold = 0;   // +0x1c, 0 bei x5
    // Levels and counts, no events: a frame can hold several simulation steps, or none.
    int drift_current = 0;        // points of the running drift
    bool drift_valid = false;     // the running drift counts (item state 0)
    bool drift_bonus = false;     // on the bonus surface (DriftManager+0x14 is not 1)
    int drift_total = 0;          // points credited so far
    int drift_broken = 0;         // drifts lost so far (DriftScoring::broken)
    bool drift_losing = false;    // +0x12 LosingMult
    bool drift_too_slow = false;  // +0x13 TooSlowToGain
    float drift_angle = 0;        // |Schräglauf| in Grad, höchstens 90 (0x4a7b00)
    struct BoardRow {
        std::string name;
        int points = 0;
        bool human = false;
        int32_t gap_ticks = 0;   // behind the player, negative = ahead (0x4353e0)
        uint32_t status = 0;     // text instead of the gap: out of the race or in the finish (0x4a33f8), 0 = none
        uint32_t car_label = 0;  // text of the car name (0x4c2a50)
    };
    std::vector<BoardRow> board;   // every racer by place, in drift by points (empty = no leaderboard)
    uint32_t drift_milestone = 0;  // text of a milestone reached in this frame (0x43ef30), 0 = none
    // --- Style-Punkte (HudStylePoints 0x4a8200, Update 0x4a83c0, Meldungen 0x4a85e0) ---
    bool style = false;  // Anzeige an (Maskenbit 0x20000)
    int style_total = 0;
    struct StyleNote {
        int item = 0;             // Zeile der Posten-Tabelle
        uint32_t name = 0;        // Sprachtext
        int points = 0;           // laufende bzw. gutgeschriebene Punkte
        int level = 1;            // > 1: "x2"
        bool continuous = false;  // läuft über die Zeit
        bool dropped = false;     // verfallen: rot
        bool banked = false;      // gutgeschrieben
    };
    std::vector<StyleNote> style_notes;  // neu seit dem letzten Bild
    // --- Drag (HudTachDrag 0x4a4a50, HudEngineHeat 0x4a5b60) ---
    bool drag = false;             // Dragrennen: drag_HUD_test.fng, Maskenbit 0x20000000 (Hitze)
    float engine_heat = 0;         // Engine+0x8c
    float shift_window = 0;        // Schaltfenster W des Gangs mal Faktor (physics/drag_shift)
    uint32_t shift_message = 0;    // Sprachtext der letzten Schaltmeldung
    int shift_message_count = 0;   // neue Meldung, wenn der Wert steigt
    bool over_rev = false;         // Güte < 0 über der Redline: roter Bereich blinkt
    uint32_t race_over_label = 0;  // "Blown Engine" / "Totaled!", 0 = "Race Over"
    bool has_finish_line = false;  // Ziellinie Rennen +0x55c/+0x560, nur auf offenen Routen ([0x78a318])
    float finish_x = 0, finish_y = 0;
    float finish_heading = 0;
};

}  // namespace nfsu::hud
