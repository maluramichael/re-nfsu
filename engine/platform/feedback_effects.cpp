#include "platform/feedback_effects.h"

namespace nfsu {
namespace {

constexpr int kJoltLengthMs = 150, kJoltPeriodMs = 75;  // 0x41a8c0

EffectKind wave_kind(FeedbackWave wave) {
    if (wave == FeedbackWave::Square) return EffectKind::Square;
    return wave == FeedbackWave::Triangle ? EffectKind::Triangle : EffectKind::Sine;
}

}  // namespace

bool is_silent(const FeedbackSignal& s) {
    return !s.spring && !s.damper && !s.steer && !s.shake && !s.jolt;
}

std::vector<EffectChange> effect_changes(const FeedbackSignal& last, const FeedbackSignal& s) {
    std::vector<EffectChange> out;
    if (s.spring != last.spring) out.push_back({FeedbackSlot::Spring, EffectKind::Spring, s.spring, s.spring});
    if (s.damper != last.damper) out.push_back({FeedbackSlot::Damper, EffectKind::Damper, s.damper, 10000});
    if (s.steer != last.steer) out.push_back({FeedbackSlot::Steer, EffectKind::Constant, s.steer});
    if (s.shake != last.shake || s.shake_period_ms != last.shake_period_ms || s.shake_wave != last.shake_wave)
        out.push_back({FeedbackSlot::Shake, wave_kind(s.shake_wave), s.shake, 0, s.shake_period_ms});
    if (s.jolt_start) out.push_back({FeedbackSlot::Jolt, EffectKind::Square, s.jolt, 0, kJoltPeriodMs, kJoltLengthMs});
    return out;
}

std::optional<EffectChange> fit_effect(EffectChange c, const EffectSupport& support) {
    switch (c.kind) {
        case EffectKind::Spring:
            if (support.spring) return c;
            if (!support.autocenter) return std::nullopt;
            c.kind = EffectKind::Autocenter;
            return c;
        case EffectKind::Damper:
            if (!support.damper) return std::nullopt;
            return c;
        case EffectKind::Constant:
            if (!support.constant) return std::nullopt;
            return c;
        default:
            break;
    }
    if (!support.sine && !support.triangle) return std::nullopt;
    const bool triangle = c.kind == EffectKind::Triangle ? support.triangle : !support.sine;
    c.kind = triangle ? EffectKind::Triangle : EffectKind::Sine;
    return c;
}

}  // namespace nfsu
