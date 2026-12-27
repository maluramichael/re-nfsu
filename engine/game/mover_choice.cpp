#include "game/mover_choice.h"

namespace nfsu {

void MoverChoice::update(Vehicle& car, Mover usual, float dt) {
    if (full_for_ > 0) {
        full_for_ -= dt;
        if (full_for_ <= 0 && car.wheels_on_ground() < 4) full_for_ = kFullAgain;
    }
    car.set_mover(full_for_ > 0 ? Mover::Full : usual);
}

}  // namespace nfsu
