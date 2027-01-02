#pragma once
// Ein laufendes Karriere-Event: das Rennobjekt des Originals (Career::CreateRaceObject 0x5a2350, Zeiger
// Career +0x88b0) mit Etappen, Ergebniszeilen, Punktwertung und Sieg. Reine Logik ohne Grafik.
//   Punkte je Etappe 0x5a29c0 (Tabelle 0x6ee3c4), Gesamtwertung 0x5a2ab0, Sieg Race::DidPlayerWin 0x5a2f10,
//   nächste Etappe DoNextRaceInEvent 0x497410.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/track_data.h"

namespace nfsu {

class Career;

// Teilnehmer in der Reihenfolge der Anmeldung (race+0x586c): zuerst der Spieler (id 0), dann die Gegner
// (id 100 + k, Race::SpawnOpponents 0x4b4040).
struct CareerEntrant {
    int id = 0;
    std::string name;
    std::string car;      // CarTypeInfo-Name
    uint32_t preset = 0;  // Preset-Hash der Gegnerzeile (assets/car_presets.h)
};

// Ergebniszeile einer Etappe (0x15c Byte: +0 Platz, +4 id, +8 im Ziel, +0x10 Zeit).
struct StageRow {
    int id = 0;
    int place = 0;          // 1 = Erster
    bool finished = false;  // +8, Bedeutung vermutet aus der Nutzung in 0x5a2ba0 und 0x5a2f10
    double time = 0;        // Sekunden
};

// Punkte für einen Platz: 8, 6, 4, 2 (0x6ee3c4, Index Platz; 0x5a29c0 nimmt Platz 0 wie Platz 1).
int tournament_points(int place);

class CareerRun {
public:
    CareerRun(CareerEvent event, int difficulty, std::vector<CareerEntrant> entrants);

    const CareerEvent& event() const { return event_; }
    int difficulty() const { return difficulty_; }
    bool is_tournament() const { return event_.kind == 1; }
    int stage_count() const { return int(event_.stages.size()); }
    int stage_index() const { return stage_; }
    const CareerStage& stage() const { return event_.stages.at(size_t(stage_)); }
    const std::vector<CareerEntrant>& entrants() const { return entrants_; }
    const CareerEntrant* entrant(int id) const;

    // Ergebnis der laufenden Etappe; ersetzt ein früheres Ergebnis derselben Etappe.
    void record_stage(std::vector<StageRow> rows);
    bool stage_recorded() const { return !results_[size_t(stage_)].empty(); }
    const std::vector<StageRow>& rows(int stage) const { return results_.at(size_t(stage)); }
    const StageRow* row(int stage, int id) const;

    // "Next Race" gibt es, wenn eine Etappe folgt (Rennobjekt vtable+4, vermutet) und der Spieler diese
    // beendet hat (0x5a2ba0).
    bool has_next_stage() const;
    bool advance();                                             // DoNextRaceInEvent 0x497410
    // A restart never takes back a won event: 0x5a2c60 (stage) and 0x5a2ca0 (event) ask 0x5a2f10 first and
    // remember the answer until the race object is built again (0x5a2930).
    void restart_stage();  // DoRestartRace 0x497260: the stage stays
    void restart_event();  // DoRestartEvent 0x4973d0

    int stage_points(int id) const;  // Punkte der laufenden Etappe
    int total_points(int id) const;  // Summe aller gefahrenen Etappen
    // Teilnehmer-Indizes nach Gesamtpunkten absteigend; bei Gleichstand bleibt die Anmeldefolge (stabile
    // Sortierung in 0x5a2ab0), der Spieler steht also vor punktgleichen Gegnern.
    std::vector<size_t> standings() const;

    // True after a restart of a won event, whatever the rerun brings. Otherwise:
    // 0x5a2f10: jede Etappe gefahren und beendet; Turnier: vorn in der Punktwertung; Time-Trial: Zeit unter dem
    // Limit; sonst in jeder Etappe Erster.
    bool player_won() const;

private:
    CareerEvent event_;  // Kopie wie race+0x58a0
    int difficulty_ = 1;
    std::vector<CareerEntrant> entrants_;
    std::vector<std::vector<StageRow>> results_;
    int stage_ = 0;
    bool won_ = false;  // won before a restart (race+0x59ec)
};

// Knöpfe des PostRaceMenu in der Karriere (Screen_PostRaceMenu 0x496240, Reihenfolge Button1..5 nach den
// Handlern; label = Sprachtext-Hash). Einzelrennen: Continue, Statistics, Restart. Turnier mit nächster Etappe:
// Quit Tournament, Statistics, Restart Tournament, Restart Race, Next Race; Turnierende: Continue, Statistics,
// Restart Tournament, Restart Race.
enum class PostRaceAction { Continue, Statistics, Restart, RestartRace, RestartEvent, NextRace, QuitTournament };
struct PostRaceButton {
    PostRaceAction action;
    uint32_t label;
};
std::vector<PostRaceButton> post_race_buttons(const CareerRun& run);

// Verlassen des Events (DoQuitRace 0x496f00, Aufgeben 0x4abb50): gewonnen -> Career::win_event, sonst quit_event.
// Liefert, ob gewonnen wurde.
bool finish_career_run(Career& career, const CareerRun& run);

}  // namespace nfsu
