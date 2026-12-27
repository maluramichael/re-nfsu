#pragma once
// Shadows in the beam of the player's headlights (enhanced look): a picture from the lamps that holds the distance to
// what they reach first. shaders/lampshadow.hlsli compares it with the distance of what is drawn.
#include <memory>

#include "core/math.h"
#include "render/device.h"

namespace nfsu {

class LampShadow {
public:
    // Only in the enhanced look, and only where the graphics card can draw into 16 bits per channel.
    static bool supported(const render::Device& device);

    explicit LampShadow(render::Device& device);

    // Selects the picture and empties it. Restoring the target is up to the caller.
    void begin(render::Device& device) const;
    render::Texture* distances() const { return distances_.get(); }

    // The beam fills only the middle half of the projection of the lamps (headlight_texture_matrix), the picture all of
    // it. Its rows run downwards like those of the beam's texture.
    static Mat4 clip(const Mat4& headlight_view_projection);

private:
    std::unique_ptr<render::Texture> distances_, depth_;
    std::unique_ptr<render::RenderTarget> target_;
};

}  // namespace nfsu
