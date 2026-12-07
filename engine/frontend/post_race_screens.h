#pragma once
// Füllt die Bildschirme nach dem Rennen aus INGAMEB.BUN: PostRaceResults.fng (Ergebnis, im Turnier mit Punkten wie
// 0x49ab60 und 0x49af90), PostRaceStats.fng (Dragrennen, 0x49cc70) und PostRaceMenu.fng (Knöpfe nach
// Screen_PostRaceMenu 0x496240). Ohne Gerät testbar.
#include <cstdint>
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/language.h"
#include "game/career_run.h"

namespace nfsu::frontend {

struct ResultRow {
    std::string name, car;
    std::string time, lead, best;  // im Turnier ausgeblendet
    int stage_points = -1;         // < 0: keine Punktwertung
    int total_points = 0;
};

// Höchstens vier Zeilen in dieser Reihenfolge; leere Zeilen werden ausgeblendet.
void fill_post_race_results(PackagePlayer& player, const std::vector<ResultRow>& rows, const LanguageTable& language);

// Schaltstatistik eines Fahrers im Dragrennen (PostRaceStatsScreen::SetupDrag 0x49cc70).
struct DragStats {
    std::string name;
    int place = 0;               // 0: kein Platz
    uint32_t retired_label = 0;  // Sprachtext statt der Zeit (Motor- oder Totalschaden)
    std::string time, behind;
    int top_speed_kmh = 0;
    int perfect = 0, shifts = 0;
};
void fill_drag_stats(PackagePlayer& player, const DragStats& stats);

// Zeilen der Turnierseiten: standings = false nach Platz der laufenden Etappe (0x49ab60), true nach Gesamtpunkten
// (0x49af90, Vergleich 0x49af70).
std::vector<ResultRow> tournament_rows(const CareerRun& run, bool standings);

// Button1..n mit den Beschriftungen, die übrigen ausgeblendet. Fokus: "Next Race", sonst Button1 (Vorgabe des
// Originals nicht gelesen, vermutet). "Statistics" ist abgeschaltet (PostRaceStats.fng gibt es nur im Drag, dort kommt
// es von allein).
void fill_post_race_menu(PackagePlayer& player, const std::vector<PostRaceButton>& buttons);
// Index in buttons zum fokussierten Knopf, -1 = keiner.
int post_race_focused(const PackagePlayer& player);

}  // namespace nfsu::frontend
