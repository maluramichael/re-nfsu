// The part of the RaceSimulation for races between games: cars that drive in another game (game/remote_car.h).
#include <algorithm>

#include "game/race_simulation.h"

namespace nfsu {

// Every game has its own player as racer 0, so the grid goes by the number of the player. In drag races the numbers
// are dealt to the four places like the cars of a race without a net (0x4b4610), with the seed of the host.
std::vector<StartPose> RaceSimulation::grid_between_games(const std::vector<StartPose>& marks, const RaceSetup& setup) {
    std::vector<int> starts = {setup.start};
    for (const RemoteEntry& e : setup.remotes) starts.push_back(e.start);
    std::vector<int> places(starts.size());
    for (size_t i = 0; i < places.size(); ++i)  // gaps in the numbers do not count
        places[i] =
            static_cast<int>(std::count_if(starts.begin(), starts.end(), [&](int other) { return other < starts[i]; }));
    if (setup.mode == DriveMode::Drag) {
        const std::vector<int> slots = DragRace::grid_slots(static_cast<int>(starts.size()), false, setup.seed);
        for (int& p : places) p = slots[static_cast<size_t>(p)];
    }
    std::vector<StartPose> grid;
    grid.reserve(places.size());
    for (const int p : places) grid.push_back(marks.at(static_cast<size_t>(p)));
    return grid;
}

RemoteState RaceSimulation::own_state() const {
    const SimRacer& me = racers_[0];
    const RacerStatus& status = race_->racer(0);
    RemoteState s;
    s.motion = me.vehicle->motion();
    s.controls = me.last_controls;
    s.controls.shift = 0;  // both are in the motion, a pressed key would come again with every step
    s.controls.nitrous = false;
    s.lap = status.lap;
    s.max_lap = status.max_lap;
    s.progress = status.progress;
    s.points = drift_[0] ? drift_[0]->total() : 0.0f;
    return s;
}

void RaceSimulation::set_remote_state(size_t racer, const RemoteState& state, float age) {
    SimRacer& r = racers_.at(racer);
    if (!r.remote || out_of_race(racer)) return;
    r.remote->receive(*r.vehicle, state, age, [&] {
        const int steps = static_cast<int>(age / kStep);
        for (int i = 0; i < steps; ++i) {
            r.vehicle->step(r.remote->controls(), kStep);
            resolve_walls(*r.vehicle);
        }
    });
    race_->set_progress(racer, state.lap, state.max_lap, state.progress);
    set_remote_points(racer, state.points);
}

void RaceSimulation::set_remote_points(size_t racer, float points) {
    if (drift_[0]) drift_[0]->set_points(static_cast<int>(racer), points);
}

void RaceSimulation::set_remote_shifts(size_t racer, const DragShifts& shifts) {
    if (drag_) drag_->set_shifts(racer, shifts);
}

}  // namespace nfsu
