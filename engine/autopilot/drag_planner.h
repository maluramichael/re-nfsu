#pragma once
// Drag driver of the autopilot (own rule): every 0.15 s he tries, with copies of the car and of the game's choice of
// lanes (DragRace::with_player), which lane keys now and shortly after and how much brake lead furthest, without a
// total loss, traffic, other cars or a fall. For the best lane he then tries when to shift up, how much throttle and
// whether to use nitrous. He only reads the race; the result are the keys of a player.
#include <vector>

#include "autopilot/parallel.h"
#include "game/player_input.h"
#include "game/race_simulation.h"

namespace nfsu::autopilot {

class DragPlanner {
public:
    // sim has to outlive the planner. attempt: repetition of the same race, each one drives in its own way.
    DragPlanner(const RaceSimulation& sim, int attempt);

    // Input for the next frame of the running race.
    ActionState drive();

private:
    struct Pedals {
        float throttle = 1;       // the over-car spins its wheels with all of it
        float shift_early = 150;  // rpm below the shift point at which he shifts up
        bool nitrous = true;      // as soon as the car can use it
    };
    struct Plan {
        int first = 0;   // lane key now: -1, 0, +1 (towards the larger lateral)
        int second = 0;  // lane key 0.3 s later
        int brake = 0;   // physics steps to brake
        Pedals pedals;
    };
    Plan choose_plan() const;
    // The plan that leads furthest. The first one stays unless another is better by more than margin (m).
    Plan best_of(const std::vector<Plan>& plans, float margin) const;
    // Metres plan gains in the look ahead, less when something goes wrong.
    float probe(const Plan& plan) const;
    // Throttle, brake, shifting and nitrous for this state of the car.
    static VehicleControls controls(const Vehicle& car, const Pedals& pedals, bool brake);

    const RaceSimulation& sim_;
    int probe_steps_;  // physics steps of the look ahead
    Plan plan_;
    int frame_ = 0;  // frames since the last decision
    bool shift_held_ = false;
    bool nitro_held_ = false;
    mutable ProbeThreads probes_;  // the probe runs of best_of
};

}  // namespace nfsu::autopilot
