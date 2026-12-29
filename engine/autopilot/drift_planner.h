#pragma once
// Drift-Fahrer des Autopiloten (eigene Regel): Alle 0,2 s probiert er mit Kopien des Autos und der echten Fahrphysik
// ein paar Eingabefolgen durch und nimmt die erste Eingabe der besten. Bewertet wird, was die Drift-Wertung zählt
// (Tempo im Quadrat mal Schwimmwinkel, nur vorwärts auf der Route), abzüglich Wandstößen, Abstand zur Fahrlinie und
// Verlassen der Straße. Das Auto selbst wird nur gelesen.
#include <vector>

#include "game/ai_driver.h"
#include "game/race_simulation.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu::autopilot {

class DriftPlanner {
public:
    // route, collision und line müssen den Planer überleben; line liefert die Punkte der Fahrlinie (line_pose).
    // max_speed (m/s): darüber nimmt er beim Folgen der Linie das Gas weg.
    // score: statt der eigenen Schätzung rechnet jede Probefahrt mit einer Kopie der Wertung des Rennens (sim),
    // kennt also Multiplikator, Verfall und Bonusbelag.
    DriftPlanner(const Route& route, const TrackCollision& collision, const AiDriver& line, float max_speed,
                 const RaceSimulation& sim, bool score);

    // Eingaben für das nächste Bild. car ist das Auto, das sie ausführt.
    VehicleControls drive(const Vehicle& car, float dt);
    // Nach einem Zurücksetzen: neu planen.
    void reset() { hold_ = 0; }

private:
    struct Plan {
        float steer;
        float throttle;
        float brake;
        float handbrake;
    };
    float evaluate(Vehicle car, const Plan& first) const;
    // Back to the line, for the end of every probe run. distance: place of the car on the route.
    VehicleControls follow(const Vehicle& car, float distance) const;

    const Route& route_;
    const TrackCollision& collision_;
    const AiDriver& line_;
    float max_speed_;
    const RaceSimulation& sim_;
    bool score_;
    VehicleControls current_;
    float hold_ = 0;
};

}  // namespace nfsu::autopilot
