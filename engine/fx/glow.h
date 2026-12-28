#pragma once
// The last step of the enhanced look: light around the bright places of the scene (docs/enhanced-look.md). The original
// has no such step, its glows are flares drawn into the scene.
#include <array>

#include "fx/filter_passes.h"
#include "gfx/multisample.h"
#include "render/device.h"

namespace nfsu::fx {

class Glow {
public:
    explicit Glow(render::Device& device);

    // Puts scene with its glow into area of target, which has the size of scene. Leaves target bound.
    void compose(render::Texture& scene, render::RenderTarget& target, const render::Viewport& area);

private:
    void create_levels(const render::Texture& scene);

    render::Device& device_;
    FilterPasses bright_, taps_, compose_;
    std::array<gfx::ColorTarget, 6> levels_;  // each half the size of the one before
    uint32_t width_ = 0, height_ = 0;
};

}  // namespace nfsu::fx
