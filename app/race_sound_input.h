#pragma once
// Brücke Simulation -> Ton: füllt audio::RaceSoundInput (audio/race_sounds.h) aus dem Rennen. Eigene Datei,
// damit die Tests dieselbe Brücke mit einem Rennen ohne Fenster fahren (tests/CMakeLists.txt).
#include "audio/race_sounds.h"
#include "game/race_simulation.h"

namespace nfsu::app {

// Countdown und LOS aus den Ereignissen der Simulation.
void add_sound_event(audio::RaceSoundInput& in, const RaceEvent& event);

// Zustand des Spielerautos nach sim.update(). Holt die Wandberührung ab (take_player_wall). car_impact kommt vom
// Aufrufer, weil take_player_impact auch die Crashkamera bedient.
void fill_sound_input(audio::RaceSoundInput& in, RaceSimulation& sim, float throttle, float car_impact);

}  // namespace nfsu::app
