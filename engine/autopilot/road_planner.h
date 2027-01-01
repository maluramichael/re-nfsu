#pragma once
// Straßenfahrer des Autopiloten (eigene Regel): folgt der fahrbaren Linie (game/ai_line, game/racing_line). Alle
// 0,2 s probt er mit Kopien des Autos, der echten Fahrphysik und den Wänden die nächsten Sekunden: eine andere Spur
// oder ein anderes Tempo für das erste Stück, danach wieder die Linie. Ausgeführt wird die beste Wahl. Hindernisse:
// Verkehr und die anderen Rennautos. Gelesen wird nur; das Ergebnis sind Eingaben.
// The best single choice is only the start: a way of several pieces, kept from decision to decision, is improved by
// small random changes, each tried over the whole look ahead (NFS-6534).
#include <cstdint>
#include <vector>

#include "autopilot/parallel.h"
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
    using Way = std::vector<Plan>;  // driven one after the other
    // Another racer or a traffic car, in the coordinates of the route.
    struct Other {
        float distance, lateral, height;
        float speed, lateral_speed;
        float half_length, half_width;
    };
    // A probe run on its way.
    struct Run {
        Vehicle car;
        RouteCursor cursor;
        int at = 0;           // point of the line
        float travelled = 0;  // m
        float penalty = 0;
        int steps = 0;      // physics steps driven
        bool lost = false;  // in a reset zone or out of the world
    };
    VehicleControls controls(const Vehicle& car, int index, const Plan& plan) const;
    // The plan held for its steps, then back to the line.
    Way hold(const Plan& plan) const;
    // Everybody the probe runs have to look out for.
    std::vector<Other> others() const;
    void advance(Run& run, const Plan& plan, int steps, const std::vector<Other>& others) const;
    // What the place costs: beside the line, in another car, in a reset zone.
    void judge_place(Run& run, const std::vector<Other>& others) const;
    // Wert einer Probefahrt: gefahrene Meter und Tempo am Ende, abzüglich Hindernissen und Abkommen.
    float probe(const Way& way, const std::vector<Other>& others) const;
    // The plans to compare: the current one first, backwards only for a car that is stuck.
    std::vector<Plan> choices(bool stuck) const;
    // The value of every way from where the car is now.
    std::vector<float> probe_all(const std::vector<Way>& ways, const std::vector<Other>& others) const;
    std::vector<float> probe_plans(const std::vector<Plan>& plans, const std::vector<Other>& others) const;
    // Adds ways backwards to plans and scores when every plan so far ends in a reset zone.
    void try_backing_off(std::vector<Plan>& plans, std::vector<float>& scores, const std::vector<Other>& others) const;
    // The way of the last decision without what has been driven since.
    Way rest_of_way() const;
    Way changed(Way way);
    // A better way, beginning with the last one and with the best single plan.
    Way improve(const Plan& best, const std::vector<Other>& others);
    float random();  // -1 to 1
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
    Way way_;  // of the last decision, plan_ is its first piece. Empty: none
    uint32_t random_ = 0;
    mutable ProbeThreads probes_;  // the probe runs of probe_all
};

}  // namespace nfsu::autopilot
