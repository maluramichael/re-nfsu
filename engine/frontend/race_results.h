#pragma once
// Nach dem Ziel ohne Grafik: die Zeilen des Ergebnisses aus dem Rennen und der Ablauf der Seiten. Ergebnis
// (PostRaceResults.fng), im Drag danach die Schaltstatistik (PostRaceStats.fng, links und rechts blättern durch die
// Fahrer), im Turnier die Gesamtwertung, in der Karriere das PostRaceMenu.fng. Die Pakete füllt post_race_screens,
// die Karriereregeln stehen in game/career_run.
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "frontend/post_race_screens.h"
#include "game/race_simulation.h"

namespace nfsu::frontend {

// "m:ss.hh"
std::string format_result_time(double seconds);

// Ergebnis ohne Punktwertung: je Platz Name, Auto, Zeit, Abstand zum Ersten und beste Runde; beim Driften die Punkte
// der Rangliste statt der Zeit. run: laufendes Karriere-Event (Namen und Autos der Gegner) oder nullptr. player:
// Fahrername des Spielers (das geladene Profil).
std::vector<ResultRow> race_result_rows(const RaceSimulation& sim, const CareerRun* run, const LanguageTable& language,
                                        const std::string& player = "Player");

// Schaltstatistik eines Fahrers im Dragrennen (Reihenfolge des Rennens, 0 = Spieler).
DragStats race_drag_stats(const RaceSimulation& sim, const CareerRun* run, size_t racer,
                          const std::string& player = "Player");

struct ResultsKeys {
    bool up = false, down = false, left = false, right = false, accept = false, back = false;
};

// Wohin es nach den Seiten geht.
enum class ResultsExit {
    Menu,        // Schnellrennen: Hauptmenü
    LeaveEvent,  // Karriere-Event abschließen oder aufgeben
    RunStage,    // die laufende Etappe fahren (run ist dafür schon vorgerückt oder zurückgesetzt)
};

class ResultsFlow {
public:
    enum class Page { Results, DragStats, Standings, Menu };
    // Zeigt ein Paket aus INGAMEB.BUN (hud::Hud::show_screen).
    using ShowScreen = std::function<PackagePlayer*(const std::string& package)>;

    // sim, language und run gehören dem Aufrufer; die Etappe muss in run schon eingetragen sein. Zeigt die erste
    // Seite.
    ResultsFlow(ShowScreen show, const LanguageTable& language, const RaceSimulation& sim, CareerRun* run,
                std::string player = "Player");

    // Prüfläufe: nach so vielen Sekunden je Seite allein weiter, 0 = nur mit Taste.
    void set_auto_advance(float seconds) { auto_advance_ = seconds; }
    std::optional<ResultsExit> update(const ResultsKeys& keys, float dt);

    Page page() const { return page_; }
    size_t stats_racer() const { return stats_racer_; }  // Fahrer auf der Statistikseite

private:
    void show_results();
    void show_drag_stats(size_t racer);
    void show_standings();
    void show_menu();
    std::optional<ResultsExit> choose(PostRaceAction action);

    ShowScreen show_;
    const LanguageTable& language_;
    const RaceSimulation& sim_;
    CareerRun* run_ = nullptr;  // nullptr: Schnellrennen
    std::string player_;
    PackagePlayer* screen_ = nullptr;
    Page page_ = Page::Results;
    size_t stats_racer_ = 0;
    std::vector<PostRaceButton> buttons_;
    float shown_for_ = 0;
    float auto_advance_ = 0;
};

}  // namespace nfsu::frontend
