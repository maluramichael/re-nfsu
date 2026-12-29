#pragma once
// Changing between forwards and backwards, as the controller of the original's drivers does it (Speed.exe 1.4, 0x45f790
// to 0x45f8b8): faster than 7 m/s the wrong way it brakes first, until 2 m/s are left.

namespace nfsu {

class DriveDirection {
public:
    struct Phase {
        bool brake = false;  // first stop
        bool reverse_gear = false;
        bool mirror_steering = false;  // the car rolls backwards, so the wheels have to turn the other way
    };
    // target: wished speed in m/s, negative is backwards. speed: along the heading.
    Phase update(float target, float speed) {
        const bool back = target < 0;
        const float wrong_way = back ? speed : -speed;
        if (wrong_way > kBrakeAbove) ready_ = false;
        if (wrong_way < kSlowEnough) ready_ = true;
        return {!ready_, back && ready_, back == ready_};
    }

    static constexpr float kBrake = 0.9f;  // 0x3f666666 at 0x45f840

private:
    static constexpr float kBrakeAbove = 7.0f;  // m/s (0x6b7490 + 0x6ccc00)
    static constexpr float kSlowEnough = 2.0f;  // m/s (0x6ccc00, 0x6ccc08)

    bool ready_ = true;
};

}  // namespace nfsu
