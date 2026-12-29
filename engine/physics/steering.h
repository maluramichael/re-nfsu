#pragma once
// Driver steering: Driver::SteerUpdate 0x460930/0x460970 with SteerLimitFromSpeed 0x460a80, SteerRateLimit 0x460de0
// and the running average 0x584500, checked against the original routine in an emulator (tests/test_steering).
#include <array>
#include <cstddef>

namespace nfsu {

// Average of the latest values (0x584500): at most N of them and none older than window seconds.
template <int N>
class TimedAverage {
public:
    explicit TimedAverage(float window) : window_(window) {}

    float add(float value, float now) {
        value_[std::size_t(head_)] = value;
        time_[std::size_t(head_)] = now;
        head_ = (head_ + 1) % N;
        if (count_ < N) ++count_;
        while (now - time_[std::size_t((head_ - count_ + N) % N)] > window_) --count_;
        float sum = 0;
        for (int i = 1; i <= count_; ++i) sum += value_[std::size_t((head_ - i + N) % N)];
        return sum / float(count_);
    }

private:
    std::array<float, N> value_{}, time_{};
    float window_;
    int head_ = 0, count_ = 0;
};

// What the steering sees in one frame.
struct SteeringFrame {
    float input = 0;          // -1..1, positive = left
    float forward_speed = 0;  // m/s along the car axis (CarState+0x390)
    float speed = 0;          // m/s
    float slip_angle = 0;     // rad, 0 below 1 m/s forward
    float throttle = 0, brake = 0, handbrake = 0;
    bool drift = false;  // drift mode: other counter steering table
    float now = 0, dt = 0;
    float collision_age = -1.0f;  // seconds since the last body contact, negative = none
    float top_speed = 0;          // m/s, theoretical top speed for the collision speed share
};

class Steering {
public:
    // One frame; ratio = phys+0x270.
    void update(const SteeringFrame& f, float ratio);
    // The driver sets the angle of the wheels itself (0x4603d0).
    void hold(float degrees);
    float degrees() const { return degrees_; }  // steering angle (Driver+0x70)

private:
    float limit_deg(const SteeringFrame& f, float average);

    float degrees_ = 0;
    float input_prev_ = 0;               // Driver+0x78
    float limit_prev_ = 0;               // Driver+0x74
    bool countersteer_ = false;          // Driver+4
    TimedAverage<33> input_{0.55f};      // Driver+8, 0x6b7374 = 0.55 s at 60 per second (0x6b737c)
    TimedAverage<9> input_rate_{0.15f};  // Driver+0x3c, 0x6b7378 = 0.15 s
};

}  // namespace nfsu
