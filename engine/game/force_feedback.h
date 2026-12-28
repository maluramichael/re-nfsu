#pragma once
// Force feedback of the player's car after Speed.exe 1.4, 0x429620: which effects play and how strong, without a
// device. Behaviour and addresses: docs/module-input.md.
#include <array>

#include "platform/feedback.h"

namespace nfsu {

class Vehicle;

struct FeedbackWheel {
    float force_x = 0, force_y = 0;  // tyre force in the wheel's frame, kN
    float steer = 0;                 // steering angle, rad
    bool grounded = false;
    int surface = 0;
};

struct FeedbackInput {
    float speed = 0;                       // m/s
    std::array<FeedbackWheel, 2> front{};  // the front wheels in the order of the car
    float bottom_out_total = 0;            // Vehicle::bottom_out_total
};

FeedbackInput feedback_input(const Vehicle& car);

// One per player and race: it remembers the last speed and the last jolt.
class ForceFeedback {
public:
    // While the player drives in the running race.
    FeedbackSignal update(const FeedbackInput& in, float dt);
    // In the pause menu, before the start and after the finish: the wheel only centres itself (0x405ba2).
    static FeedbackSignal parked();

private:
    void start_jolt(float strength);

    float previous_speed_ = 0;
    float bottom_out_ = 0;
    double clock_ = 0;
    double jolt_at_ = -1.0;
    int jolt_ = 0;
    bool jolt_started_ = false;
};

}  // namespace nfsu
