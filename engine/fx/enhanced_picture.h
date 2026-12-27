#pragma once
// A whole scene in the enhanced look, for modes without the post processing of a race (fx/post_process.h).
#include <memory>

#include "fx/glow.h"
#include "gfx/multisample.h"
#include "render/device.h"

namespace nfsu::fx {

// Takes the place of the back buffer while the scene is drawn. Does nothing with the original look.
class EnhancedPicture {
public:
    // Draws into the picture from now on. It starts with argb, not with what the back buffer holds.
    void begin(render::Device& device, uint32_t argb);
    // Puts the picture with its glow into the back buffer and draws there again.
    void end(render::Device& device);

private:
    void create(render::Device& device);

    std::unique_ptr<render::Texture> depth_;
    gfx::ColorTarget samples_;  // drawn into
    gfx::ColorTarget picture_;  // the average of the samples
    std::unique_ptr<Glow> glow_;
    bool failed_ = false;
};

}  // namespace nfsu::fx
