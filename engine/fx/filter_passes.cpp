#include "fx/filter_passes.h"

#include <cstddef>

#include "gfx/draw_helpers.h"
#include "shaders/filter_vs.h"

namespace nfsu::fx {

FilterPasses::FilterPasses(render::Device& device, const render::ShaderCode& pixel)
    : device_(device),
      layout_({{0, 0, offsetof(FilterVertex, x), 3, render::AttributeType::Float, false, 0},
               {6, 0, offsetof(FilterVertex, uv) + 0, 2, render::AttributeType::Float, false, 0},
               {7, 0, offsetof(FilterVertex, uv) + 8, 2, render::AttributeType::Float, false, 0},
               {8, 0, offsetof(FilterVertex, uv) + 16, 2, render::AttributeType::Float, false, 0},
               {9, 0, offsetof(FilterVertex, uv) + 24, 2, render::AttributeType::Float, false, 0}},
              {{0, sizeof(FilterVertex)}}),
      program_(gfx::make_program(
          device, g_filter_vs, pixel,
          {{{"a_position", 0}, {"a_texcoord0", 6}, {"a_texcoord1", 7}, {"a_texcoord2", 8}, {"a_texcoord3", 9}},
           {{"FilterParams", 0, {{0, 0, 4, 0, render::ShaderStage::Fragment}}}},
           {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}}})),
      params_(gfx::make_uniform_buffer(device, sizeof(FilterWeights))) {
    using render::BlendFactor;
    constexpr std::array<std::array<BlendFactor, 2>, 4> kFactors = {
        {{BlendFactor::One, BlendFactor::Zero},
         {BlendFactor::BlendFactor, BlendFactor::InvBlendFactor},
         {BlendFactor::Zero, BlendFactor::BlendFactor},
         {BlendFactor::One, BlendFactor::One}}};
    for (size_t i = 0; i < pipelines_.size(); ++i) {
        render::PipelineDesc desc;
        desc.program = program_.get();
        desc.layout = &layout_;
        desc.depth.test = false;
        desc.depth.write = false;
        desc.cull = render::CullMode::None;
        desc.alpha_test = false;
        desc.blend.enabled = static_cast<FilterBlend>(i) != FilterBlend::Opaque;
        desc.blend.src = kFactors[i][0];
        desc.blend.dst = kFactors[i][1];
        pipelines_[i] = device.create_pipeline(desc);
    }
}

void FilterPasses::run(render::RenderTarget& target, const Sources& sources, const FilterPass& pass,
                       FilterBlend blend) {
    device_.set_render_target(&target);
    if (pass.area) device_.set_viewport(*pass.area);
    device_.bind_pipeline(pipelines_[static_cast<size_t>(blend)].get());
    params_->update(0, pass.weights.data(), sizeof(pass.weights));
    device_.set_constant_buffer(0, params_.get());
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    for (uint32_t i = 0; i < sources.size(); ++i)
        if (sources[i]) device_.set_texture(i, sources[i], sampler);
    device_.draw_immediate(render::PrimitiveTopology::TriangleFan, 4, pass.quad.data(), sizeof(FilterVertex));
}

}  // namespace nfsu::fx
