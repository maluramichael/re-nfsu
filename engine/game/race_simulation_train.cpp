// The train in the race (game/train.h): every car can hit it, traffic too, only a player starts it (0x428401).
#include <algorithm>

#include "game/race_simulation.h"

namespace nfsu {

void RaceSimulation::step_train(Train& train, bool running) {
    for (size_t p = 0; running && p < humans_; ++p) train.watch(*racers_[p].vehicle);
    train.step(step_);
    if (traffic_) traffic_->collide(train);
    for (size_t i = 0; i < racers_.size(); ++i) {
        if (out_of_race(i)) continue;
        const float hit = train.collide(*racers_[i].vehicle);
        if (hit <= 0) continue;
        if (drag_ && running && can_crash(i)) drag_->impact(i, hit, CrashInto::Train);
        if (!human(i)) continue;
        player_impact_[i] = (std::max)(player_impact_[i], hit);
        if (hit > step_impact_[i]) step_impact_[i] = hit, step_wall_[i] = false;
    }
}

}  // namespace nfsu
