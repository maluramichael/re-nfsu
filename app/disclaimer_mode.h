#pragma once
// Mode "disclaimer": the notice between the films of the intro (frontend/disclaimer_screen.h), then the next mode.
#include "frontend/disclaimer_screen.h"
#include "frontend/feng_renderer.h"
#include "gfx/border_fill.h"
#include "gfx/texture_cache.h"
#include "mode.h"

namespace nfsu::app {

// The start of the game outside North America (0x6fa1bc): EA logo, THX, the notice, title film, then what follows.
ModeRequest intro_request(const std::string& data_dir, const GameLanguage& language, ModeRequest then);

class DisclaimerMode final : public Mode {
public:
    DisclaimerMode(Context& ctx, const ModeRequest& request);
    ~DisclaimerMode() override;
    DisclaimerMode(const DisclaimerMode&) = delete;
    DisclaimerMode& operator=(const DisclaimerMode&) = delete;
    DisclaimerMode(DisclaimerMode&&) = delete;
    DisclaimerMode& operator=(DisclaimerMode&&) = delete;
    const char* name() const override { return "disclaimer"; }
    void update(float dt) override;
    void draw() override;
    void observe(autopilot::Scene& scene) const override;
    void release_device_resources() override { border_.release(); }

private:
    Context& ctx_;
    ModeRequest then_;
    frontend::DisclaimerScreen screen_;
    TextureCache textures_;
    frontend::FengRenderer renderer_;
    BorderFill border_;
    bool first_ = true;
    bool done_ = false;
};

}  // namespace nfsu::app
