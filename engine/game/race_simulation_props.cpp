// Street props in the race (game/street_props.h): every car on the track can hit them.
#include "game/race_simulation.h"

namespace nfsu {

void RaceSimulation::step_props() {
    const auto step = static_cast<float>(step_);
    for (size_t i = 0; i < racers_.size(); ++i)
        if (!out_of_race(i)) props_->collide(*racers_[i].vehicle, step);
    for (size_t k = 0; traffic_ && k < traffic_->size(); ++k)
        if (traffic_->visible(k)) props_->collide(*traffic_->car(k).vehicle, step);
    std::vector<Vec3> viewers;
    viewers.reserve(humans_);
    for (size_t p = 0; p < humans_; ++p) viewers.push_back(racers_[p].vehicle->position());
    props_->step(step, viewers);
}

}  // namespace nfsu
