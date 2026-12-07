#pragma once
// Drag-Fahrer des Autopiloten (eigene Regel): Alle 0,15 s probt er mit Kopien des Autos und der Spurwahl des Spiels
// (DragRace::with_player), welche Spurtasten jetzt und kurz danach und wie viel Bremse am weitesten führen, ohne
// Totalschaden, Verkehr, andere Autos oder einen Sturz. Gas, Schalten und Nitro nach festen Regeln. Gelesen wird nur;
// das Ergebnis sind die Tasten eines Spielers.
#include "game/player_input.h"
#include "game/race_simulation.h"

namespace nfsu::autopilot {

class DragPlanner {
public:
    // sim muss den Planer überleben. attempt: Wiederholung desselben Rennens, jede hat ihre Fahrweise.
    DragPlanner(const RaceSimulation& sim, int attempt);

    // Eingaben für das nächste Bild im laufenden Rennen.
    ActionState drive();

private:
    struct Style {
        float gas = 1;          // Gasstellung, das Über-Auto dreht sonst durch
        bool traction = false;  // bei Schlupf nicht hochschalten, bei zu niedriger Drehzahl zurück
    };
    struct Plan {
        int first = 0;   // Spurtaste jetzt: -1, 0, +1 (zur größeren Querablage)
        int second = 0;  // Spurtaste 0,3 s später
        int brake = 0;   // so viele Physikschritte bremsen
    };
    // Gas, Bremse, Schalten und Nitro für diesen Stand des Autos.
    VehicleControls pedals(const Vehicle& car, bool brake) const;
    float probe(const Plan& plan) const;

    const RaceSimulation& sim_;
    Style style_;
    Plan plan_;
    int frame_ = 0;  // Bilder seit der letzten Entscheidung
    bool shift_held_ = false;
    bool nitro_held_ = false;
};

}  // namespace nfsu::autopilot
