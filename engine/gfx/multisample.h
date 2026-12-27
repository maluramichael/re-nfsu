#pragma once
// Smooth edges of the enhanced look: a picture with several samples per pixel, averaged into a plain one.
#include <cstdint>
#include <memory>

#include "render/device.h"

namespace nfsu::gfx {

struct SceneFormat {
    render::Format color = render::Format::BGRA8;
    uint32_t samples = 1;
};

// What the look draws the scene into. The original look: 8 bits per channel and one sample.
SceneFormat scene_format(const render::Device& device);

struct ColorTarget {
    std::unique_ptr<render::Texture> color;
    std::unique_ptr<render::RenderTarget> target;
};

// A plain picture, or one with more samples per pixel, that shares the depth of others.
ColorTarget make_color_target(render::Device& device, const render::TextureDesc& desc, render::Texture* depth);

// Averages the samples. Both have the same size.
void resolve(render::Device& device, render::RenderTarget& from, render::RenderTarget& to);

}  // namespace nfsu::gfx
