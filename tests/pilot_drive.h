#pragma once
// Ein Rennen ohne Grafik mit dem Fahrer des Autopiloten, auf demselben Weg wie die Spielereingabe im Rennen
// (app/race_mode: Quelle, PlayerInput, set_player_controls, "Zurücksetzen"). Für Tests, die ein Rennen zu Ende
// fahren müssen.
#include <functional>
#include <memory>

#include "autopilot/race_pilot.h"
#include "game/player_input.h"
#include "game/race_simulation.h"

namespace nfsu::test {

struct PilotDrive {
    double seconds = 0;  // gefahrene Spielzeit samt Countdown
    int respots = 0;
};

// Über-Auto, mit dem die Tests und der Autopilot fahren (tools/autopilot.ps1), im Drift autopilot_car(mode).
constexpr OverCar kPilotCar = kAutopilotCar;

// Wiederholungen, die ein Test dem Fahrer zugesteht (wie der Autopilot, der ein verlorenes Rennen neu startet).
constexpr int kAttempts = 6;

// watch: nach jedem Schritt (Messfahrten).
inline PilotDrive drive_with_pilot(RaceSimulation& sim, bool drag, double limit_seconds = 600, int attempt = 0,
                                   const std::function<void(const RaceSimulation&)>& watch = {}) {
    autopilot::RacePilot pilot(sim, attempt);
    ActionState pad;
    PlayerInput input;
    input.add_source(std::make_unique<PadSource>(pad));
    input.set_automatic(!drag);  // im Drag immer Handschaltung
    PilotDrive out;
    int steps = 0;
    // Der Zeitschritt wie im Spiel mit -turbo (app/main.cpp): die Differenz einer mitlaufenden Uhr. Er schwankt in der
    // letzten Stelle, die Physik macht dadurch in manchen Bildern keinen oder zwei Schritte.
    double clock = 0;
    for (;
         steps < int(limit_seconds * 60) && !sim.race().racer(0).finished && sim.race().state() != RaceState::Finished;
         ++steps) {
        const double before = clock;
        clock += 1.0 / 60;
        const float dt = float(clock - before);
        pad = pilot.drive(dt);
        input.update();
        if (input.pressed(GameAction::Respot)) sim.request_player_reset();
        sim.set_player_controls(input.controls());
        sim.update(dt);
        if (watch) watch(sim);
    }
    out.seconds = steps / 60.0;
    out.respots = pilot.respots();
    return out;
}

}  // namespace nfsu::test
