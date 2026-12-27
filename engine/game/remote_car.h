#pragma once
// The car of another player in a race between games. Its owner computes it and tells how it moves ten times a second.
// In between it drives on here with the inputs of its owner, as in Speed.exe 1.4: a position is put into the car, which
// then does the steps from the time of sending up to now (0x4375e0), and the difference to what was shown so far wears
// off over the next steps (0x438030).
#include <string>

#include "physics/car_info.h"
#include "physics/vehicle.h"
#include "physics/vehicle_motion.h"

namespace nfsu {

// The car of another player in a race between games.
struct RemoteEntry {
    std::string name, car;
    UpgradeSpec upgrades;
    int start = 0;  // number of the player, gives the place on the grid
};

struct RemoteState {
    VehicleMotion motion;
    VehicleControls controls;
    int lap = -1, max_lap = 0;  // RacerStatus of the owner
    float progress = 0;
    float points = 0;  // drift: what is banked so far
};

class RemoteCar {
public:
    // age: seconds since the owner sent it. drive does one step of the car.
    template <class Drive>
    void receive(Vehicle& car, const RemoteState& state, float age, float step, Drive drive) {
        silent_for_ = 0;
        if (deaf_for_ > 0) return;
        const VehicleMotion shown = car.motion();
        controls_ = state.controls;
        age_ = age;
        car.set_motion(state.motion);
        const int steps = static_cast<int>(age / step);
        for (int i = 0; i < steps; ++i) drive();
        keep_shown(car, shown);
    }
    // Before every step: brings the car closer to where it really is.
    void before_step(Vehicle& car, float step);
    // Hit by the car of this game. The owner learns of it later, so what comes in until then would undo the push.
    void bumped(float impulse);
    const VehicleControls& controls() const { return controls_; }

private:
    void keep_shown(Vehicle& car, const VehicleMotion& shown);

    VehicleControls controls_;
    Vec3 shift_;  // still missing to the real place
    Vec3 turn_;   // the same for the direction, rad around the axes of the world
    float age_ = 0;
    float silent_for_ = 0;
    float deaf_for_ = 0;
};

}  // namespace nfsu
