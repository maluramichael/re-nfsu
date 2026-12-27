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
// Race between games: the points of online reputation won or lost (0x497aaf), on the same page.
void fill_reputation(PackagePlayer& player, int change);
void fill_drag_stats(PackagePlayer& player, const DragStats& stats);

// Abrechnung der Style-Punkte eines Rennens (StyleAnimator.fng 0x49f8b0) und der Hinweis auf Freigeschaltetes
// (RewardPopup.fng 0x49e9d0).
struct StyleResult {
    struct Row {
        uint32_t name = 0;  // Sprachtext des Postens
        int points = 0;
    };
    std::vector<Row> rows;
    int multiplier = 1;              // Ruf des Autos, ganzzahlig
    int before = 0;                  // Punkte im Profil vor dem Rennen
    std::vector<int> thresholds;     // alle Schwellen der Belohnungen, für den Balken
    std::vector<uint32_t> unlocked;  // Sprachtexte der neu erreichten Belohnungen
    int sum() const;                 // Summe der Posten
};
// Anteil des Balkens: Punktestand durch die nächste Schwelle darüber (0x49f690), 1 ohne weitere.
float style_bar_ratio(const StyleResult& style, int points);
// shown < rows.size(): Posten shown läuft ein; sonst die Endansicht mit Faktor und Rennsumme.
void fill_style_animator(PackagePlayer& player, const StyleResult& style, size_t shown, const std::string& name);
void fill_reward_popup(PackagePlayer& player, uint32_t reward, const LanguageTable& language);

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
