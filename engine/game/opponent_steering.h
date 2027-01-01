#pragma once
// Steering of the original's drivers towards a point on their path (Speed.exe 1.4: look-ahead 0x45fb30, controller
// 0x45e970). docs/module-dynamics/opponents.md, "Racing lines of the opponents".
#include "core/math.h"
#include "game/error_window.h"
#include "game/vehicle_state.h"

namespace nfsu {

// Metres along the path to the point the driver steers at.
float opponent_look_ahead(float speed);

class OpponentSteering {
public:
    // car_class: performance class 0 to 3.
    explicit OpponentSteering(int car_class) : car_class_(car_class) {}

    // One frame, returns the angle of the front wheels in rad, positive to the left. sign: -1 for a car that rolls
    // backwards.
    float update(const VehicleState& car, Vec3 target, float sign, float dt);
    void release();

private:
    [[nodiscard]] float limit_rate(float wanted, float speed, float dt) const;

    int car_class_;
    ErrorWindow<5> heading_;   // target against the direction the car points in
    ErrorWindow<5> movement_;  // against the direction it moves in
    float angle_ = 0;
};

}  // namespace nfsu
