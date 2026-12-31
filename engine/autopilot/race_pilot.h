#pragma once
// Fahrer des Autopiloten (-autopilot, -showcase): liest das Rennen nur und liefert Eingaben wie ein Gamepad
// (ActionState: Lenken, Gas, Bremse, Handbremse, Schalten, Nitro, Zurücksetzen). Er setzt keinen Zustand; die
// Eingaben gehen über PlayerInput denselben Weg wie Tastatur und Pad des Spielers.
//   Straße: Folgen der fahrbaren Linie mit Probefahrten (autopilot/road_planner)
//   Drag:   Probefahrten mit der Spurwahl des Spiels (autopilot/drag_planner)
//   Drift:  a search ahead with copies of the car (autopilot/drift_search), further attempts autopilot/drift_planner
#include <memory>

#include "autopilot/drag_planner.h"
#include "autopilot/drift_driver.h"
#include "autopilot/road_planner.h"
#include "game/ai_driver.h"
#include "game/player_input.h"
#include "game/race_simulation.h"

namespace nfsu::autopilot {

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
    ActionState drive_road(RoadPlanner& road, float dt);
    ActionState drive_drag(float dt);
    ActionState drive_drift(float dt);
    // Kommt das Auto nicht voran, drückt er "Zurücksetzen".
    bool wants_respot(float dt);

    const RaceSimulation& sim_;
    std::unique_ptr<RoadPlanner> road_;
    std::unique_ptr<AiDriver> line_;  // nur Drift: Linie für drift_
    std::unique_ptr<DriftDriver> drift_;
    std::unique_ptr<RoadPlanner> rescue_;  // Drift: holt das festgefahrene Auto heraus
    bool rescuing_ = false;
    float rescue_until_ = 0;      // gefahrene Meter auf der Route, bis dahin fährt rescue_
    double last_reset_hold_ = 0;  // s, Race::reset_hold in the last frame
    float best_distance_ = 0;     // gefahrene Meter auf der Route (Runde + Anteil)
    float stalled_for_ = 0;
    float respot_wait_ = 0;
    int respots_ = 0;
    bool nitro_held_ = false;  // Straße: Nitrotaste im letzten Bild gedrückt
    // Drag
    std::unique_ptr<DragPlanner> drag_;
    float launch_gas_ = 0.3f;
};

}  // namespace nfsu::autopilot
