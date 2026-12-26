#include "fx/post_process_common.h"

#include <algorithm>

namespace nfsu::fx {
namespace {
constexpr uint32_t kStreakFade = 0x008296b4;  // 0x409bca: D3DRS_BLENDFACTOR of the fading pass
constexpr float kStreakStep = 1.0f / 60.0f;
}  // namespace

void PostProcessCommon::fade_light_streaks(float dt) {
    streak_due_ += dt;
    streak_step_ = has_scene_target() && (streak_reset_ || streak_due_ >= 0.75f * kStreakStep);
    if (!streak_step_) return;
    streak_due_ = std::clamp(streak_due_ - kStreakStep, -0.25f * kStreakStep, kStreakStep);
    const uint32_t fade = streak_reset_ ? 0u : kStreakFade;
    streak_reset_ = false;
    fade_trail(fade);
}

}  // namespace nfsu::fx
