#pragma once
// Which effects of a wheel change from one FeedbackSignal to the next, without a device. DirectInput (Windows) and
// SDL_Haptic (macOS, Linux) both play them. Effects and their values as EZWheel of Speed.exe 1.4, 0x41bda0 / 0x419900
// / 0x41c070.
#include <optional>
#include <vector>

#include "platform/feedback.h"

namespace nfsu {

enum class FeedbackSlot { Spring, Damper, Steer, Shake, Jolt };
constexpr int kFeedbackSlots = 5;

// Autocenter is the self-centring built into a device, only fit_effect asks for it.
enum class EffectKind { Spring, Damper, Constant, Sine, Square, Triangle, Autocenter };

// One change of one effect. level 0 stops it. Strengths are 0..10000, the constant force and the damper signed.
struct EffectChange {
    FeedbackSlot slot = FeedbackSlot::Spring;
    EffectKind kind = EffectKind::Spring;
    int level = 0;
    int saturation = 0;  // spring and damper
    int period_ms = 0;   // waves
    int length_ms = 0;   // a pulse of this length which starts anew, 0: until the next change
};

// Nothing to play: no device needs to be taken for it.
[[nodiscard]] bool is_silent(const FeedbackSignal& s);
[[nodiscard]] std::vector<EffectChange> effect_changes(const FeedbackSignal& last, const FeedbackSignal& s);

// The effects a device reports. SDL 2 knows no square wave at all.
struct EffectSupport {
    bool spring = false, damper = false, constant = false, sine = false, triangle = false, autocenter = false;
};

// The change as this device can play it: a wave it lacks becomes another one, a spring it lacks its self-centring, any
// other effect it lacks is left out.
[[nodiscard]] std::optional<EffectChange> fit_effect(EffectChange change, const EffectSupport& support);

}  // namespace nfsu
