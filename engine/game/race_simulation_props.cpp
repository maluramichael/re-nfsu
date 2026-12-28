// Street props in the race (game/street_props.h): every car on the track can hit them.
#include "game/race_simulation.h"

namespace nfsu {

void RaceSimulation::step_props() {
    const auto step = static_cast<float>(step_);
    auto collide = [&](Vehicle& vehicle, size_t car) {
        for (PropHit& hit : props_->collide(vehicle, step)) {
            hit.car = car;
            if (prop_hits_.size() < kKeptContacts) prop_hits_.push_back(hit);
        }
    };
    for (size_t i = 0; i < racers_.size(); ++i)
        if (!out_of_race(i)) collide(*racers_[i].vehicle, i);
    for (size_t k = 0; traffic_ && k < traffic_->size(); ++k)
        if (traffic_->visible(k)) collide(*traffic_->car(k).vehicle, racers_.size() + k);
    std::vector<Vec3> viewers;
    viewers.reserve(humans_);
    for (size_t p = 0; p < humans_; ++p) viewers.push_back(racers_[p].vehicle->position());
    props_->step(step, viewers);
}

}  // namespace nfsu
