#pragma once
// Straßenfahrer des Autopiloten (eigene Regel): folgt der fahrbaren Linie (game/ai_line, game/racing_line). Alle
// 0,2 s probt er mit Kopien des Autos, der echten Fahrphysik und den Wänden die nächsten Sekunden: eine andere Spur
// oder ein anderes Tempo für das erste Stück, danach wieder die Linie. Ausgeführt wird die beste Wahl. Hindernisse:
// Verkehr und die anderen Rennautos. Gelesen wird nur; das Ergebnis sind Eingaben.
#include <vector>

#include "game/race_simulation.h"
#include "game/racing_line.h"

namespace nfsu::autopilot {

class RoadPlanner {
public:
    // sim muss den Planer überleben. attempt: Wiederholung desselben Rennens, jede hat ihre Fahrweise.
    RoadPlanner(const RaceSimulation& sim, int attempt);

    // Eingaben für das nächste Bild.
    VehicleControls drive(float dt);
    // Nach einem Zurücksetzen: den Linienpunkt neu suchen.
    void reset();

private:
    struct Plan {
        float offset = 0;  // m neben der Linie
        float pace = 1;    // Anteil am erlaubten Tempo
        int reverse = 0;   // rückwärts: -1 oder +1 Lenken, 2 gerade
        int steps = 48;    // physics steps (0.8 s) the probe drives it before it goes back to the line
    };
    VehicleControls controls(const Vehicle& car, int index, const Plan& plan) const;
    // Wert einer Probefahrt: gefahrene Meter und Tempo am Ende, abzüglich Wänden, Hindernissen und Abkommen.
    float probe(Vehicle car, int index, const Plan& plan) const;
    // The plans to compare: the current one first, backwards only for a car that is stuck.
    std::vector<Plan> choices(bool stuck) const;
    // The value of every plan from where the car is now.
    std::vector<float> probe_all(const std::vector<Plan>& plans) const;
    // Adds ways backwards to plans and scores when every plan so far ends in a reset zone.
    void try_backing_off(std::vector<Plan>& plans, std::vector<float>& scores) const;
    bool in_reset_zone(Vec3 p) const;

    const RaceSimulation& sim_;
    RacingLine line_;
    std::vector<TrackZone> zones_;
    bool closed_ = false;
    float tail_ = 1;  // Tempo der Probefahrt nach der Wahl
    int index_ = 0;
    float hold_ = 0;
    float slow_for_ = 0;
    Plan plan_;
};

}  // namespace nfsu::autopilot
