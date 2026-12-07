#pragma once
// Nach dem Ziel: Ergebnis (PostRaceResults.fng, im Turnier Etappenwertung und Gesamtwertung), im Drag danach die
// Schaltstatistik (PostRaceStats.fng, links und rechts blättern durch die Fahrer) und in der Karriere
// das PostRaceMenu.fng mit nächster Etappe, Neustart und Verlassen. Die Logik steht in game/career_run, die
// Texte in frontend/post_race_screens; hier nur Tasten und Moduswechsel.
#include <optional>
#include <vector>

#include "game/career_run.h"
#include "game/race_simulation.h"
#include "hud/hud.h"
#include "mode.h"

namespace nfsu::app {

struct PostRaceKeys {
    bool up = false, down = false, left = false, right = false, accept = false, back = false;
};

class PostRace {
public:
    // Trägt das Ergebnis der Etappe in das laufende Karriere-Event ein (request.career) und zeigt die erste Seite.
    PostRace(Context& ctx, hud::Hud& hud, const RaceSimulation& sim, const ModeRequest& request);
    // Liefert den Moduswechsel, wenn die Seiten durch sind.
    std::optional<ModeRequest> update(const PostRaceKeys& keys, float dt);

private:
    enum class Page { Results, DragStats, Standings, Menu };
    void show_results();
    void show_drag_stats(size_t racer);
    void show_standings();
    void show_menu();
    std::optional<ModeRequest> choose(PostRaceAction action);

    Context& ctx_;
    hud::Hud& hud_;
    const RaceSimulation& sim_;
    ModeRequest request_;
    CareerRun* run_ = nullptr;  // nullptr: Schnellrennen
    Page page_ = Page::Results;
    size_t stats_racer_ = 0;  // Fahrer auf der Statistikseite
    std::vector<PostRaceButton> buttons_;
    float shown_for_ = 0;  // -testpilot: Seiten laufen allein weiter
};

// Fahrername des Spielers: das geladene Profil, sonst "Player".
std::string player_name(const Context& ctx);
// Rennen der laufenden Etappe des Karriere-Events als Moduswunsch (ctx.career->run muss gesetzt sein).
ModeRequest career_race_request(const CareerStore& store);
// Karriere-Event verlassen (auch mitten drin: Niederlage, 0x4abb50), speichern wie der Autosave 0x4c96f0 und zurück
// in den Knotenpunkt, davor der Story-Film des Events für Sieg oder Niederlage.
ModeRequest leave_career_race(Context& ctx);

}  // namespace nfsu::app
