#include "gfx/native_sprite.h"

#include <cstddef>

#include "gfx/native_render.h"
#include "platform/os.h"
#include "shaders/sprite_ps.h"
#include "shaders/sprite_vs.h"

namespace nfsu::gfx {
namespace {

struct SpriteParams {
    int mode;
    int pad0, pad1, pad2;
};
static_assert(sizeof(SpriteParams) == 16, "std140 SpriteParams layout");

}  // namespace

SpriteRenderer::SpriteRenderer(render::Device& device, bool blend, SpriteMode mode, render::ColorMask color_mask)
    : device_(device),
      layout_({{0, 0, offsetof(SpriteVertex, x), 4, render::AttributeType::Float, false, 0},
               {4, 0, offsetof(SpriteVertex, color), 4, render::AttributeType::UByteBGRA, true, 0},
               {6, 0, offsetof(SpriteVertex, u), 2, render::AttributeType::Float, false, 0}},
              {{0, sizeof(SpriteVertex)}}) {
    program_ =
        make_program(device_, reinterpret_cast<const char*>(g_sprite_vs), reinterpret_cast<const char*>(g_sprite_ps),
                     {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}}, {{"SpriteParams", 0}}, {{"s0", 0}});
    render::PipelineDesc pd;
    pd.program = program_.get();
    pd.layout = &layout_;
    pd.blend.enabled = blend;
    pd.blend.src = render::BlendFactor::SrcAlpha;
    pd.blend.dst = render::BlendFactor::InvSrcAlpha;
    pd.depth.test = false;
    pd.depth.write = false;
    pd.cull = render::CullMode::None;
    pd.color_mask = color_mask;
    pipeline_ = device_.create_pipeline(pd);
    params_ = make_uniform_buffer(device_, sizeof(SpriteParams));
    const SpriteParams params{static_cast<int>(mode), 0, 0, 0};
    params_->update(0, &params, sizeof(params));
}

void SpriteRenderer::draw(render::Texture* texture, const render::SamplerDesc& sampler, const SpriteVertex* vertices,
                          uint32_t vertex_count, render::PrimitiveTopology topology) {
    if (!vertices || vertex_count == 0) return;
    device_.bind_pipeline(pipeline_.get());
    device_.set_constant_buffer(0, params_.get());
    device_.set_texture(0, texture, sampler);
    device_.draw_immediate(topology, vertex_count, vertices, sizeof(SpriteVertex));
}

}  // namespace nfsu::gfx
