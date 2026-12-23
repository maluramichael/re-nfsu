#include "gfx/native_sprite.h"

#ifndef _WIN32
#include <cstddef>

#include "gfx/native_render.h"

namespace nfsu::gfx {
namespace {

const char* const kSpriteVs = R"GLSL(
in vec4 a_position;
in vec4 a_color0;
in vec2 a_texcoord0;
out vec4 v_color;
out vec2 v_uv;
void main() {
    vec4 clip = render_pixel_to_clip(a_position.xy, a_position.z);
    float inv_w = 1.0 / a_position.w;
    gl_Position = vec4(clip.xyz * inv_w, inv_w);
    v_color = render_bgra(a_color0);
    v_uv = a_texcoord0;
}
)GLSL";

const char* const kSpriteFs = R"GLSL(
layout(std140) uniform SpriteParams {
    int sprite_mode;
    int pad0;
    int pad1;
    int pad2;
} sprite_params;
uniform sampler2D s0;
in vec4 v_color;
in vec2 v_uv;
void main() {
    vec4 texel = texture(s0, v_uv);
    vec4 c;
    if (sprite_params.sprite_mode == 0) c = texel * v_color;
    else if (sprite_params.sprite_mode == 1) c = clamp(texel * v_color * 2.0, 0.0, 1.0);
    else c = texel;
    render_out(c);
}
)GLSL";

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
    program_ = make_program(device_, kSpriteVs, kSpriteFs, {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}},
                            {{"SpriteParams", 0}}, {{"s0", 0}});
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
#endif
