#pragma once
// Straßenfahrer des Autopiloten (eigene Regel): folgt der fahrbaren Linie (game/ai_line, game/racing_line). Alle
// 0,25 s probt er mit einer Kopie des Autos und der echten Fahrphysik, ob das glattgeht; sonst probiert er andere
// Spuren und Tempi (auch rückwärts) und nimmt die beste. Hindernisse: Verkehr und die anderen Rennautos.
#include <vector>

#include "game/race_simulation.h"
#include "game/racing_line.h"

namespace nfsu::autopilot {

class RoadPlanner {
public:
    // sim muss den Planer überleben. grip: Faktor auf Kurventempo und Bremsverzögerung (Fahrweise).
    RoadPlanner(const RaceSimulation& sim, float grip);

    // Eingaben für das nächste Bild.
    VehicleControls drive(float dt);
    // Nach einem Zurücksetzen: den Linienpunkt neu suchen.
    void reset();

private:
    struct Plan {
        float offset = 0;  // m neben der Linie
        float pace = 1;    // Anteil am erlaubten Tempo
        int reverse = 0;   // rückwärts: -1 oder +1 Lenken, 2 gerade
    };
    struct Result {
        float score = 0;
        bool clean = false;
    };
    VehicleControls controls(const Vehicle& car, int index, const Plan& plan) const;
    Result probe(Vehicle car, int index, const Plan& plan) const;
    bool in_reset_zone(Vec3 p) const;

    const RaceSimulation& sim_;
    RacingLine line_;
    std::vector<TrackZone> zones_;
    bool closed_ = false;
    int index_ = 0;
    float hold_ = 0;
    float reverse_for_ = 0;
    float slow_for_ = 0;
    Plan plan_;
};

}  // namespace nfsu::autopilot
