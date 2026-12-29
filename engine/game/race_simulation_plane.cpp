// The plane in the race (game/plane.h): any car near a player starts it, opponents and traffic too (0x420eed).
#include <algorithm>

#include "game/race_simulation.h"

namespace nfsu {
namespace {

constexpr float kNearPlayer = 100;  // m, 0x6b7c50: only cars this close to a player start anything beside the road

}  // namespace

void RaceSimulation::step_plane(Plane& plane) {
    const auto watch = [&](const Vehicle& car) {
        const bool near = std::any_of(racers_.begin(), racers_.begin() + std::ptrdiff_t(humans_), [&](const auto& p) {
            const Vec3 way = car.position() - p.vehicle->position();
            return dot(way, way) < kNearPlayer * kNearPlayer;
        });
        if (near) plane.watch(car.position(), race_->route().reverse());
    };
    for (size_t i = 0; i < racers_.size(); ++i)
        if (!out_of_race(i)) watch(*racers_[i].vehicle);
    for (size_t k = 0; traffic_ && k < traffic_->size(); ++k)
        if (traffic_->visible(k)) watch(*traffic_->car(k).vehicle);
    plane.step(step_);
}

}  // namespace nfsu
