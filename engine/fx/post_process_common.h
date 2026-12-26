#pragma once
// What both post processing backends share: the timing of the light streak trail (0x409b70) and the pass count.
#include <cstdint>

namespace nfsu::fx {

class PostProcessCommon {
public:
    PostProcessCommon() = default;
    virtual ~PostProcessCommon() = default;
    PostProcessCommon(const PostProcessCommon&) = delete;
    PostProcessCommon& operator=(const PostProcessCommon&) = delete;
    PostProcessCommon(PostProcessCommon&&) = delete;
    PostProcessCommon& operator=(PostProcessCommon&&) = delete;

    // Light streaks 0x409b70: a second target of window size keeps the flares and fades by 0x8296b4 per step (red
    // 0.51, green 0.59, blue 0.71). At most 60 steps a second, so the trail does not depend on the frame rate.
    // Per frame: fade after begin_scene_target, draw every flare of the frame through draw_into_streaks (depth of
    // the scene; skipped on frames without a step), then add_light_streaks adds the target onto the scene.
    void fade_light_streaks(float dt);
    // The frame drawn so far is thrown away: the next fade empties the trail and draws into it again.
    void reset_light_streaks() { streak_reset_ = true; }
    int blur_passes() const { return blur_passes_; }  // for the tests and the log

protected:
    // Multiplies the trail target with the blend factor fade (0xAARRGGBB).
    virtual void fade_trail(uint32_t fade) = 0;
    virtual bool has_scene_target() const = 0;

    bool streak_step() const { return streak_step_; }  // this frame draws into the trail
    void count_blur_pass() { ++blur_passes_; }

private:
    float streak_due_ = 0;  // seconds not yet faded
    bool streak_step_ = false;
    bool streak_reset_ = false;
    int blur_passes_ = 0;
};

}  // namespace nfsu::fx
