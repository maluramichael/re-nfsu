// Force feedback without a device (game/force_feedback, Speed.exe 1.4 0x429620), and its way to the input sources.
#include <memory>

#include "check.h"
#include "frontend/menu_wheel.h"
#include "game/force_feedback.h"
#include "game/player_input.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kFrame = 1.0f / 30.0f;
constexpr int kDirt = 8, kRoad = 1, kPuddle = 13, kGrass = 15;

FeedbackInput rolling(float speed, int surface = kRoad) {
    FeedbackInput in;
    in.speed = speed;
    for (FeedbackWheel& w : in.front) w = {0, 0, 0, true, surface};
    return in;
}

struct Recorder final : InputSource {
    FeedbackSignal* last;
    explicit Recorder(FeedbackSignal* out) : last(out) {}
    void poll(ActionState&) override {}
    void feedback(const FeedbackSignal& s) override { *last = s; }
};

}  // namespace

NFSU_TEST(force_feedback_signals) {
    check(ForceFeedback::parked().spring == 7000, "parked: centring spring");

    ForceFeedback f;
    FeedbackSignal s = f.update(rolling(0), kFrame);
    check(s.spring == 0 && s.damper == 8627 && s.steer == 0 && s.shake == 0, "standing: heavy wheel, no force");

    FeedbackInput turning = rolling(20);
    turning.front[0].force_y = turning.front[1].force_y = 4.25f;  // half of the full side force
    s = f.update(turning, kFrame);
    check(s.steer == 4313 && s.damper == 0 && s.jolt == 0, "cornering: force to the side of the tyres, wheel free");
    turning.front[0].force_y = turning.front[1].force_y = -40.0f;
    check(f.update(turning, kFrame).steer == -8627, "the force is capped");

    s = f.update(rolling(20, kDirt), kFrame);
    check(s.shake == 5098 && s.shake_period_ms == 80 && s.shake_wave == FeedbackWave::Sine, "dirt shakes");
    FeedbackInput verge = rolling(20);
    verge.front[1].surface = kGrass;
    s = f.update(verge, kFrame);
    check(s.shake == 1960 && s.shake_period_ms == 20 && s.shake_wave == FeedbackWave::Triangle,
          "one wheel on the grass shakes half as much");

    check(f.update(rolling(30, kPuddle), kFrame).damper == -10000, "puddle at speed: the wheel goes loose");

    // Crash: 20 m/s gone in one frame.
    s = f.update(rolling(10), kFrame);
    check(s.jolt == 10000 && s.jolt_start, "crash: full jolt");
    s = f.update(rolling(10), kFrame);
    check(s.jolt == 10000 && !s.jolt_start, "the jolt lasts, it does not start again");
    for (int i = 0; i < 5; ++i) s = f.update(rolling(10), kFrame);
    check(s.jolt == 0, "after 0.15 s it is over");

    FeedbackInput landing = rolling(10);
    landing.bottom_out_total = 2.0f;
    s = f.update(landing, kFrame);
    check(s.jolt == 3333 && s.jolt_start, "bump stops: half a jolt");

    FeedbackInput flying = rolling(40, kDirt);
    for (FeedbackWheel& w : flying.front) w.grounded = false;
    flying.bottom_out_total = 2.0f;
    for (int i = 0; i < 6; ++i) s = f.update(flying, kFrame);
    check(!s.spring && !s.damper && !s.steer && !s.shake && !s.jolt, "in the air the wheel rests");

    FeedbackSignal got;
    PlayerInput input;
    input.add_source(std::make_unique<Recorder>(&got));
    input.feedback(ForceFeedback::parked());
    check(got.spring == 7000, "the signal reaches the sources of the player");
}

NFSU_TEST(force_feedback_menu_spring) {
    FeedbackSignal got;
    int opened = 0;
    frontend::MenuWheel wheel([&] {
        ++opened;
        return std::make_unique<Recorder>(&got);
    });
    wheel.update(false);
    check(opened == 0 && got.spring == 0, "vibration off or a hidden run: no device is opened");

    wheel.update(true);
    wheel.update(true);
    check(opened == 1 && got.spring == 7000, "the menu keeps one device open and centres the wheel");
    check(!got.damper && !got.steer && !got.shake && !got.jolt, "nothing but the spring");

    got = {};
    wheel.update(false);
    wheel.update(false);
    check(opened == 1 && got.spring == 0, "switched off: no signal any more");
    wheel.update(true);
    check(opened == 2 && got.spring == 7000, "switched on again: the device is opened again");
}
