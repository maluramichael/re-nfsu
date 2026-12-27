#pragma once
// Brücke Simulation -> Ton: füllt audio::RaceSoundInput (audio/race_sounds.h) aus dem Rennen. Eigene Datei,
// damit die Tests dieselbe Brücke mit einem Rennen ohne Fenster fahren (tests/CMakeLists.txt).
#include <vector>

#include "assets/car_parts.h"
#include "audio/engine_sound.h"
#include "audio/race_sounds.h"
#include "game/race_simulation.h"
#include "scene/camera_view.h"

namespace nfsu::app {

// Countdown und LOS aus den Ereignissen der Simulation.
void add_sound_event(audio::RaceSoundInput& in, const RaceEvent& event);

// Zustand des Spielerautos nach sim.update(). Holt die Wandberührung ab (take_player_wall). car_impact kommt vom
// Aufrufer, weil take_player_impact auch die Crashkamera bedient.
void fill_sound_input(audio::RaceSoundInput& in, RaceSimulation& sim, float car_impact);

// The racers for audio::EngineSounds: engine family, level and sound record, [0] is the player.
std::vector<audio::EngineCar> engine_cars(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types);
// What their engines do in this frame, heard from the camera.
void fill_engine_frame(audio::EngineFrame& frame, const RaceSimulation& sim, const CameraView& camera,
                       audio::EngineView view);

// Engine level and turbo of the player's car for audio::RaceSounds.
audio::RaceSoundCar player_sound_car(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types);
// Which kinds of traffic (Traffic::kinds) are trucks and buses, with the low horn.
std::vector<bool> large_traffic(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types);
// The player's engine and place, the camera and the traffic. engines: this frame, from fill_engine_frame.
void fill_sound_scene(audio::RaceSoundInput& in, const RaceSimulation& sim, const audio::EngineFrame& engines,
                      const std::vector<bool>& large_kinds);

}  // namespace nfsu::app
