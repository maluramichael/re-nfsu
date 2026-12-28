#pragma once
// Full screen passes: a quad over the whole target or a part of it, four taps into textures and four parameters for the
// pixel shader.
#include <array>
#include <memory>

#include "fx/filter_quad.h"
#include "render/device.h"

namespace nfsu::fx {

// How the result meets what the target holds. Mix and Fade take their factor from Device::set_blend_color.
enum class FilterBlend { Opaque, Mix, Fade, Add };

class FilterPasses {
public:
    using Sources = std::array<render::Texture*, 4>;

    // pixel: the pixel shader, shaders/filter.ps or one with the same inputs.
    FilterPasses(render::Device& device, const render::ShaderCode& pixel);

    // Leaves target bound.
    void run(render::RenderTarget& target, const Sources& sources, const FilterPass& pass, FilterBlend blend);

private:
    render::Device& device_;
    render::VertexLayout layout_;
    std::unique_ptr<render::Program> program_;
    std::array<std::unique_ptr<render::Pipeline>, 4> pipelines_;  // by FilterBlend
    std::unique_ptr<render::Buffer> params_;
};

}  // namespace nfsu::fx
