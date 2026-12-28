#include "game/force_feedback.h"

#include <algorithm>

#include "core/sim_math.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

// All from Speed.exe 1.4, 0x429620.
constexpr float kFullForce = 10000.0f;           // DI_FFNOMINALMAX
constexpr float kStrongForce = 8627.45f;         // 220 of 255, 0x6ccd50
constexpr float kTyreForceForFullSteer = 17.0f;  // kN of both front tyres, 0x700db4
constexpr float kSteerFromSpeed = 1.0f;          // m/s, below that no steering force
constexpr float kLightSpeed = 13.0f;             // m/s, from here on the wheel turns freely and shaking is full
constexpr float kImpactSpeedLoss = 4.0f;         // m/s lost in one frame
constexpr float kImpactSpeedRange = 15.0f;
constexpr float kBottomOutMin = 0.05f;  // bump stop impulses of one frame
constexpr float kBottomOutFull = 4.0f;
constexpr float kBottomOutForce = 6666.67f;
constexpr double kJoltPause = 0.15;  // s between two jolts, also the length of one (0x41a8c0)
constexpr int kPuddle = 13;
constexpr float kAquaplaneSpeed = 23.0f;  // m/s
constexpr int kParkedSpring = 7000;       // 0x405ba2
constexpr int kMaxShakePeriodMs = 150;    // 0x41b210

// Rough surfaces (physics/surface_table), strength in steps of 0..255.
struct Shake {
    int surface;
    int strength;
    int period_ms;
    FeedbackWave wave;
};
constexpr Shake kShakes[] = {
    {8, 130, 80, FeedbackWave::Sine},       // dirt
    {9, 110, 80, FeedbackWave::Sine},       // gravel
    {10, 70, 90, FeedbackWave::Square},     // rough road
    {11, 120, 100, FeedbackWave::Square},   // cobblestone
    {15, 100, 40, FeedbackWave::Triangle},  // grass
};

Shake shake_of(const FeedbackWheel& wheel) {
    for (const Shake& s : kShakes)
        if (wheel.grounded && s.surface == wheel.surface) return s;
    return {wheel.surface, 0, 0, FeedbackWave::Sine};
}

// Force of the front tyres to the left of the car turns into the force on the steering axis, with the sign as it is.
int steer_force(const FeedbackInput& in) {
    if (in.speed <= kSteerFromSpeed) return 0;
    float side = 0;
    for (const FeedbackWheel& w : in.front) side += w.force_x * sim::sin(w.steer) + w.force_y * sim::cos(w.steer);
    const float force = side / kTyreForceForFullSteer * kStrongForce;
    return int(std::clamp(force, -kStrongForce, kStrongForce));
}

}  // namespace

FeedbackInput feedback_input(const Vehicle& car) {
    FeedbackInput in;
    in.speed = car.speed();
    in.bottom_out_total = car.bottom_out_total();
    size_t next = 0;
    for (int i = 0; i < 4 && next < in.front.size(); ++i) {
        const WheelState& w = car.wheel(i);
        if (w.front) in.front[next++] = {w.force_x, w.force_y, w.steer, w.grounded, w.surface};
    }
    return in;
}

FeedbackSignal ForceFeedback::parked() {
    FeedbackSignal s;
    s.spring = kParkedSpring;
    return s;
}

// The original keeps one time for both kinds of jolt: the next one waits until the last is over.
void ForceFeedback::start_jolt(float strength) {
    if (jolt_at_ >= 0 && clock_ - jolt_at_ < kJoltPause) return;
    jolt_at_ = clock_;
    jolt_ = int(strength);
    jolt_started_ = true;
}

FeedbackSignal ForceFeedback::update(const FeedbackInput& in, float dt) {
    clock_ += dt;
    jolt_started_ = false;

    const float lost = previous_speed_ - in.speed;
    previous_speed_ = in.speed;
    if (lost > kImpactSpeedLoss) start_jolt(std::min(1.0f, (lost - kImpactSpeedLoss) / kImpactSpeedRange) * kFullForce);
    const float bottomed = in.bottom_out_total - bottom_out_;
    bottom_out_ = in.bottom_out_total;
    if (bottomed > kBottomOutMin) start_jolt(std::min(1.0f, bottomed / kBottomOutFull) * kBottomOutForce);

    FeedbackSignal s;
    if (jolt_at_ >= 0 && clock_ - jolt_at_ < kJoltPause) {
        s.jolt = jolt_;
        s.jolt_start = jolt_started_;
    }
    // Both front wheels in the air: everything but the jolt rests (0x41b670).
    if (!in.front[0].grounded && !in.front[1].grounded) return s;

    const float pace = std::min(1.0f, in.speed / kLightSpeed);
    s.steer = steer_force(in);
    s.damper = int((1.0f - pace) * kStrongForce);
    const bool puddle = in.front[0].surface == kPuddle || in.front[1].surface == kPuddle;
    if (puddle && in.speed > kAquaplaneSpeed) s.damper = -int(kFullForce);  // 0x41af40

    const Shake a = shake_of(in.front[0]);
    const Shake b = shake_of(in.front[1]);
    const int strength = (a.strength + b.strength) / 2;  // whole steps, as the original
    s.shake = int(float(strength) * pace * (kFullForce / 255.0f));
    s.shake_period_ms = std::min((a.period_ms + b.period_ms) / 2, kMaxShakePeriodMs);
    s.shake_wave = b.wave;  // the original takes the waveform from the second wheel alone
    return s;
}

}  // namespace nfsu
