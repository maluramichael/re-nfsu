#include "fx/effects_renderer.h"

#include <algorithm>
#include <cstddef>

#include "gfx/native_render.h"
#include "platform/os.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"

namespace nfsu::fx {
namespace {

constexpr size_t kQuadsPerDraw = 300;  // 0x40484b: alle 300 Vierecke ein Aufruf
constexpr float kAlphaRef = 0xaa / 255.0f;

}  // namespace

void EffectsRenderer::init_backend(GfxDevice* device) {
    program_ = gfx::make_program(
        *device, reinterpret_cast<const char*>(g_particle_vs), reinterpret_cast<const char*>(g_particle_ps),
        {{"a_position", 0}, {"a_color0", 4}, {"a_texcoord0", 6}}, {{"ViewProj", 0}}, {{"s0", 0}});
    layout_ =
        render::VertexLayout({{0, 0, offsetof(ParticleVertex, x), 3, render::AttributeType::Float, false, 0},
                              {4, 0, offsetof(ParticleVertex, color), 4, render::AttributeType::UByteBGRA, true, 0},
                              {6, 0, offsetof(ParticleVertex, u), 2, render::AttributeType::Float, false, 0}},
                             {{0, sizeof(ParticleVertex)}});
    for (int blend = 0; blend < 3; ++blend) {
        for (int test = 0; test < 2; ++test) {
            render::PipelineDesc pd;
            pd.program = program_.get();
            pd.layout = &layout_;
            pd.blend.enabled = blend != 0;
            pd.blend.src = render::BlendFactor::SrcAlpha;
            pd.blend.dst = blend == 2 ? render::BlendFactor::One : render::BlendFactor::InvSrcAlpha;
            pd.depth.test = true;
            pd.depth.write = false;
            pd.depth.func = render::CompareFunc::LessEqual;
            pd.cull = render::CullMode::None;
            pd.alpha_test = test != 0;
            pd.alpha_func = render::CompareFunc::GreaterEqual;
            pd.alpha_ref = kAlphaRef;
            pipelines_[blend][test] = device->create_pipeline(pd);
        }
    }
    view_proj_ = gfx::make_uniform_buffer(*device, 64);
    sampler_ = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
}

render::Pipeline* EffectsRenderer::pipeline_for(bool blend_enabled, bool additive, bool alpha_test) {
    const int blend = !blend_enabled ? 0 : (additive ? 2 : 1);
    return pipelines_[blend][alpha_test ? 1 : 0].get();
}

void EffectsRenderer::bind_texture(render::Device* device, uint32_t hash, Blending blending) {
    const TextureMaterial* m = material(hash);
    const TextureBlend blend = m ? m->blend : TextureBlend::None;
    const bool blend_enabled = blending == Blending::Always || blend != TextureBlend::None;
    const bool additive = blend == TextureBlend::Additive;
    const bool test = m && m->alpha_test;
    device->bind_pipeline(pipeline_for(blend_enabled, additive, test));
    device->set_texture(0, textures_.find(hash), sampler_);
}

void EffectsRenderer::draw_particles(render::Device* device, const std::vector<ParticleBatch>& batches,
                                     const Mat4& view_proj) {
    if (batches.empty()) return;
    const render::StateSnapshot saved = device->save_state();
    float matrix[16];
    gfx::upload_mat4_row(matrix, view_proj.m);
    view_proj_->update(0, matrix, sizeof(matrix));
    device->set_constant_buffer(0, view_proj_.get());
    for (const ParticleBatch& b : batches) {
        bind_texture(device, b.def->texture_hash, Blending::Always);
        const size_t quads = b.vertices.size() / 4;
        for (size_t first = 0; first < quads; first += kQuadsPerDraw) {
            const size_t n = (std::min)(kQuadsPerDraw, quads - first);
            device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, uint32_t(n * 4),
                                           b.vertices.data() + first * 4, sizeof(ParticleVertex), indices_.data(),
                                           uint32_t(n * 6), false);
        }
    }
    device->restore_state(saved);
}

void EffectsRenderer::draw_flares(render::Device* device, const std::vector<FlareQuad>& quads, const Mat4& view_proj) {
    if (quads.empty()) return;
    const render::StateSnapshot saved = device->save_state();
    float matrix[16];
    gfx::upload_mat4_row(matrix, view_proj.m);
    view_proj_->update(0, matrix, sizeof(matrix));
    device->set_constant_buffer(0, view_proj_.get());
    for (auto& vertices : flare_vertices_) vertices.clear();
    for (const FlareQuad& q : quads) {
        if (q.texture < 0 || q.texture >= int(flare_vertices_.size())) continue;
        std::vector<ParticleVertex>& vertices = flare_vertices_[size_t(q.texture)];
        vertices.insert(vertices.end(), q.corners.begin(), q.corners.end());
    }
    // All three flare textures are additive, so drawing them grouped by texture in batches gives the same
    // image with one texture bind and a few indexed draws instead of one draw per quad.
    for (size_t texture = 0; texture < flare_vertices_.size(); ++texture) {
        const std::vector<ParticleVertex>& vertices = flare_vertices_[texture];
        const size_t count = vertices.size() / 4;
        if (count == 0) continue;
        bind_texture(device, kFlareTextureHashes[texture], Blending::FromTexture);
        for (size_t first = 0; first < count; first += kQuadsPerDraw) {
            const size_t n = (std::min)(kQuadsPerDraw, count - first);
            device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, uint32_t(n * 4),
                                           vertices.data() + first * 4, sizeof(ParticleVertex), indices_.data(),
                                           uint32_t(n * 6), false);
        }
    }
    device->restore_state(saved);
}
}  // namespace nfsu::fx
