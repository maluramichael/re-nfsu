// Force feedback without a device (game/force_feedback, Speed.exe 1.4 0x429620), and its way to the input sources.
#include <memory>

#include "check.h"
#include "frontend/menu_wheel.h"
#include "game/force_feedback.h"
#include "game/player_input.h"
#include "platform/feedback_effects.h"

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

// Which effects a wheel is told to play, and what is left of them on a device that lacks some (no device needed).
NFSU_TEST(force_feedback_effects) {
    const FeedbackSignal off;
    check(is_silent(off), "no signal is silent");

    std::vector<EffectChange> c = effect_changes(off, ForceFeedback::parked());
    check(c.size() == 1 && c[0].kind == EffectKind::Spring && c[0].level == 7000 && c[0].saturation == 7000,
          "parked: the spring alone");

    FeedbackSignal drive;
    drive.damper = -10000;
    drive.steer = -4000;
    drive.shake = 2000;
    drive.shake_period_ms = 90;
    drive.shake_wave = FeedbackWave::Square;
    drive.jolt = 6000;
    drive.jolt_start = true;
    c = effect_changes(off, drive);
    check(c.size() == 4 && c[0].kind == EffectKind::Damper && c[1].kind == EffectKind::Constant && c[1].level == -4000,
          "loose wheel and side force");
    check(c[2].kind == EffectKind::Square && c[2].period_ms == 90 && c[2].length_ms == 0, "rough road: a lasting wave");
    check(c[3].slot == FeedbackSlot::Jolt && c[3].level == 6000 && c[3].length_ms == 150 && c[3].period_ms == 75,
          "jolt: a short pulse");

    FeedbackSignal held = drive;
    held.jolt_start = false;
    check(effect_changes(drive, held).empty(), "nothing changes: nothing is sent");
    c = effect_changes(held, off);
    check(c.size() == 3 && c[0].level == 0 && c[1].level == 0 && c[2].level == 0, "gone: stopped, the pulse runs out");

    const EffectSupport all{true, true, true, true, true};
    EffectSupport constant_only, no_sine = all, no_triangle = all;
    constant_only.constant = true;
    no_sine.sine = false;
    no_triangle.triangle = false;
    const EffectChange square{FeedbackSlot::Shake, EffectKind::Square, 100};
    const EffectChange triangle{FeedbackSlot::Shake, EffectKind::Triangle, 100};
    check(fit_effect(square, all)->kind == EffectKind::Sine, "no square wave: sine");
    check(fit_effect(triangle, all)->kind == EffectKind::Triangle, "triangle stays");
    check(fit_effect(triangle, no_triangle)->kind == EffectKind::Sine, "no triangle: sine");
    check(fit_effect(square, no_sine)->kind == EffectKind::Triangle, "no sine: triangle");
    check(!fit_effect(square, constant_only), "no waves: no shaking");
    check(!fit_effect({FeedbackSlot::Spring, EffectKind::Spring, 100}, constant_only), "no spring: left out");
    EffectSupport self_centring = constant_only, both = all;
    self_centring.autocenter = both.autocenter = true;
    const EffectChange spring{FeedbackSlot::Spring, EffectKind::Spring, 7000, 7000};
    check(fit_effect(spring, self_centring)->kind == EffectKind::Autocenter, "no spring: the wheel centres itself");
    check(fit_effect(spring, self_centring)->level == 7000, "as strong as the spring");
    check(fit_effect(spring, both)->kind == EffectKind::Spring, "a spring effect goes before self-centring");
    check(!fit_effect({FeedbackSlot::Damper, EffectKind::Damper, 100}, self_centring), "self-centring is no damper");
    check(!fit_effect({FeedbackSlot::Damper, EffectKind::Damper, 100}, constant_only), "no damper: left out");
    check(fit_effect({FeedbackSlot::Steer, EffectKind::Constant, -100}, constant_only)->level == -100,
          "the side force stays");
}
