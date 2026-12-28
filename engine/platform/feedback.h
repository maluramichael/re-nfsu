#pragma once
// What a wheel or pad is to play at one moment. Strengths are DirectInput units 0..10000 (game/force_feedback.h works
// them out, Joystick::set_feedback plays them).

namespace nfsu {

enum class FeedbackWave { Sine, Square, Triangle };

struct FeedbackSignal {
    int spring = 0;  // centring spring
    int damper = 0;  // resistance of the wheel, negative: the wheel goes loose
    int steer = 0;   // constant force on the steering axis, -10000..10000
    int jolt = 0;    // square pulse of an impact, held while it lasts
    bool jolt_start = false;
    int shake = 0;  // periodic shaking of a rough surface
    int shake_period_ms = 0;
    FeedbackWave shake_wave = FeedbackWave::Sine;
};

}  // namespace nfsu
