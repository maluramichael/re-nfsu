#pragma once
// What the tests of the race sounds drive with.
#include "audio/sound_commands.h"

namespace nfsu::test {

// Straight ahead along x with all wheels on the ground, a surface for each side.
inline audio::RaceSoundInput on_road(float speed, int left, int right) {
    audio::RaceSoundInput in;
    in.speed = speed;
    in.velocity = {speed, 0, 0};
    for (size_t k = 0; k < in.wheels.size(); ++k) {
        in.wheels[k].grounded = true;
        in.wheels[k].left = k % 2 == 0;
        in.wheels[k].front = k < 2;
        in.wheels[k].surface = k % 2 == 0 ? left : right;
    }
    return in;
}

}  // namespace nfsu::test
