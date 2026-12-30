#pragma once
// Nach dem Ziel: die Seiten führt frontend/race_results (Ergebnis, Drag-Statistik, Gesamtwertung, PostRaceMenu), die
// Karriereregeln stehen in game/career_run. Hier nur das Eintragen der Etappe und die Moduswechsel.
#include <memory>
#include <optional>
#include <vector>

#include "frontend/race_results.h"
#include "game/race_stats.h"
#include "hud/hud.h"
#include "mode.h"

namespace nfsu::app {

class PostRace {
public:
    // Trägt das Ergebnis der Etappe in das laufende Karriere-Event ein (request.career) und zeigt die erste Seite.
    PostRace(Context& ctx, hud::Hud& hud, const RaceSimulation& sim, const ModeRequest& request);
    // Liefert den Moduswechsel, wenn die Seiten durch sind.
    std::optional<ModeRequest> update(const frontend::ResultsKeys& keys, float dt);
    void refresh();                                 // the places have changed (race between games)
    void request_quit() { flow_->request_quit(); }  // window close asks "QUIT TO WINDOWS ?" over the page
    const frontend::ResultsFlow* flow() const { return flow_.get(); }
    frontend::ResultsKeys point(const frontend::MenuPointer& pointer, const std::vector<frontend::Font>* fonts) {
        return flow_->point(pointer, fonts);
    }
    // The bar and the question of QUIT over the page.
    void draw_windows(hud::Hud& hud, const ScreenRect& ui) const;

private:
    // Race between games: the places change while others are still driving.
    void show_reputation();

    Context& ctx_;
    ModeRequest request_;
    std::unique_ptr<frontend::ResultsFlow> flow_;
    std::vector<StyleReward> style_rewards_;
    int style_points_ = 0;  // wird beim Verlassen der Seiten verbucht
    int record_slot_ = -1;  // Magazin für einen Streckenrekord, -1 ohne
    int laps_ = 0;
    RaceStats stats_;  // dieses Rennen für die Statistik, ebenso verbucht
};

// Fahrername des Spielers: das geladene Profil, sonst "Player".
std::string player_name(const Context& ctx);
// Rennen der laufenden Etappe des Karriere-Events als Moduswunsch (ctx.career->run muss gesetzt sein).
ModeRequest career_race_request(const CareerStore& store);
// First race of several tracks in a row: the opponents and the empty points table for all of them.
ModeRequest first_series_race(const Context& ctx, ModeRequest race, const std::vector<QuickRaceStage>& stages);
// Karriere-Event verlassen (auch mitten drin: Niederlage, 0x4abb50), speichern wie der Autosave 0x4c96f0 und zurück
// in den Knotenpunkt, davor der Story-Film des Events für Sieg oder Niederlage.
ModeRequest leave_career_race(Context& ctx);

}  // namespace nfsu::app
