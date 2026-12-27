#pragma once
// Which of its two physics a car drives with (Speed.exe 1.4, 0x425150): the player and everybody in a drag race with
// the full one, opponents and traffic that was hit with the simple one. A car the player hit gets the full one for a
// while (0x44c860), so the crash the player looks at is computed well.
#include "physics/vehicle.h"

namespace nfsu {

class MoverChoice {
public:
    // The player hit this car, or the race has not started yet.
    void full_for_a_while() { full_for_ = kFullTime; }
    // Once per step before the car drives (0x44b378): the full physics while the time runs, then the usual one.
    void update(Vehicle& car, Mover usual, float dt);

private:
    static constexpr float kFullTime = 5.0f;   // s, 0x6b7708
    static constexpr float kFullAgain = 1.0f;  // s more while not all four wheels are on the ground, 0x44b3c4

    float full_for_ = 0;
};

}  // namespace nfsu
