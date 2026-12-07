#pragma once
// Fahrer des Autopiloten (-autopilot, -showcase): liest das Rennen nur und liefert Eingaben wie ein Gamepad
// (ActionState: Lenken, Gas, Bremse, Handbremse, Schalten, Nitro, Zurücksetzen). Er setzt keinen Zustand; die
// Eingaben gehen über PlayerInput denselben Weg wie Tastatur und Pad des Spielers.
//   Straße: Folgen der fahrbaren Linie mit Probefahrten (autopilot/road_planner)
//   Drag:   Spurwahl mit den Lenktasten, Schalten an der Schaltdrehzahl (game/drag_race)
//   Drift:  vorausschauende Suche mit Kopien des Autos (autopilot/drift_planner)
#include <memory>

#include "autopilot/drift_planner.h"
#include "autopilot/road_planner.h"
#include "game/ai_driver.h"
#include "game/player_input.h"
#include "game/race_simulation.h"

namespace nfsu::autopilot {

// Fahrweise im Drag, wechselt mit jeder Wiederholung.
struct DragStyle {
    float top = 1e3f;         // m/s
    bool check_next = false;  // auch die Folgespur der eigenen prüfen
    bool traction = false;    // bei Schlupf nicht hochschalten, bei zu niedriger Drehzahl zurück
    float gas = 1.0f;         // Gasstellung, das Über-Auto dreht sonst durch
};

class RacePilot {
public:
    // sim muss den Fahrer überleben. attempt: Wiederholung desselben Rennens (0 = erster Versuch), der Fahrer fährt
    // dann anders (ein Spieler auch). Baut die Fahrlinie, kostet 0,4 bis 3 s.
    explicit RacePilot(const RaceSimulation& sim, int attempt = 0);

    // Eingaben für das nächste Bild (dt Spielzeit). Vor RaceSimulation::update aufrufen.
    ActionState drive(float dt);

    // Wie oft er die Taste "Zurücksetzen" gedrückt hat.
    int respots() const { return respots_; }

private:
    ActionState drive_road(float dt);
    ActionState drive_drag(float dt);
    ActionState drive_drift(float dt);
    // Kommt das Auto nicht voran, drückt er "Zurücksetzen".
    bool wants_respot(float dt);

    const RaceSimulation& sim_;
    std::unique_ptr<RoadPlanner> road_;
    std::unique_ptr<AiDriver> line_;  // nur Drift: Linie für drift_
    std::unique_ptr<DriftPlanner> drift_;
    Vec3 last_position_;
    bool has_position_ = false;
    float best_distance_ = 0;  // gefahrene Meter auf der Route (Runde + Anteil)
    float stalled_for_ = 0;
    float respot_wait_ = 0;
    int respots_ = 0;
    // Drag
    DragStyle style_;
    float tap_wait_ = 0;
    int tap_ = 0;  // gedrückte Spurtaste dieses Bildes
    bool shift_held_ = false;
    bool nitro_held_ = false;
    float launch_gas_ = 0.3f;
};

}  // namespace nfsu::autopilot
