#include "fx/effects_renderer.h"

#include <algorithm>
#include <cstddef>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/log.h"
#include "platform/os.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"
#ifdef _WIN32
#include "gfx/shader.h"
#else
#include "gfx/native_render.h"
#endif

namespace nfsu::fx {
namespace {

constexpr size_t kQuadsPerDraw = 300;  // 0x40484b: alle 300 Vierecke ein Aufruf

#ifdef _WIN32
constexpr DWORD kParticleFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
#else
constexpr float kAlphaRef = 0xaa / 255.0f;
#endif

}  // namespace

EffectsRenderer::EffectsRenderer(GfxDevice* device, const std::string& data_dir) : textures_(device) {
#ifndef _WIN32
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
#else
    shader_ = std::make_unique<ShaderProgram>(device, g_particle_vs, g_particle_ps);
#endif
    const std::string global = path_join(data_dir, "Global");
    // Partikeltexturen: das ganze TPK von INGAMEB (Effekte, Funken, Qualm, Feuer).
    const std::string ingame = path_join(global, "INGAMEB.BUN");
    if (file_exists(ingame)) {
        const ChunkFile f = ChunkFile::load(ingame);
        textures_.add_all(load_texture_packs(f));
        for (const TextureMaterial& m : load_texture_materials(f)) materials_[m.hash] = m;
    } else {
        log_line("Effekte: %s fehlt, Partikel ohne Textur", ingame.c_str());
    }
    // Lichtschein: nur die drei Texturen aus GLOBALB (0x6f3ee8).
    const std::string globalb = path_join(global, "GLOBALB.BUN");
    if (file_exists(globalb)) {
        const ChunkFile f = ChunkFile::load(globalb);
        for (const TextureImage& img : load_texture_packs(f))
            if (std::find(kFlareTextureHashes.begin(), kFlareTextureHashes.end(), img.hash) !=
                kFlareTextureHashes.end())
                textures_.add(img);
        for (const TextureMaterial& m : load_texture_materials(f))
            if (std::find(kFlareTextureHashes.begin(), kFlareTextureHashes.end(), m.hash) != kFlareTextureHashes.end())
                materials_[m.hash] = m;
    }
    // Indizes 0,1,2 0,2,3 je Viereck (gemeinsamer Indexpuffer [0x7187b0], Reihenfolge vermutet).
    indices_.reserve(kQuadsPerDraw * 6);
    for (size_t q = 0; q < kQuadsPerDraw; ++q) {
        const uint16_t b = uint16_t(q * 4);
        for (uint16_t i : {uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(0), uint16_t(2), uint16_t(3)})
            indices_.push_back(uint16_t(b + i));
    }
    log_line("Effekte: %u Texturen, %u Texturrecords", unsigned(textures_.size()), unsigned(materials_.size()));
}

EffectsRenderer::~EffectsRenderer() = default;

const TextureMaterial* EffectsRenderer::material(uint32_t hash) const {
    auto it = materials_.find(hash);
    return it != materials_.end() ? &it->second : nullptr;
}

#ifdef _WIN32
void EffectsRenderer::bind_texture(IDirect3DDevice9* device, uint32_t hash, bool force_blend) {
    device->SetTexture(0, textures_.find(hash));
    const TextureMaterial* m = material(hash);
    const TextureBlend blend = m ? m->blend : TextureBlend::None;
    // 0x40f3d0 -> RenderState_SetTranslucency 0x410550: 1 -> SRCALPHA/INVSRCALPHA, 2 -> SRCALPHA/ONE.
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, (force_blend || blend != TextureBlend::None) ? TRUE : FALSE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
    // RenderState_SetAlphaTest 0x410650: +0x55 == 1 -> Alphatest mit Referenz 0xaa.
    const bool test = m && m->alpha_test;
    device->SetRenderState(D3DRS_ALPHATESTENABLE, test ? TRUE : FALSE);
    device->SetRenderState(D3DRS_ALPHAREF, 0xaa);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
}

void EffectsRenderer::draw_particles(IDirect3DDevice9* device, const std::vector<ParticleBatch>& batches,
                                     const Mat4& view_proj) {
    if (batches.empty()) return;
    IDirect3DStateBlock9* saved = nullptr;
    device->CreateStateBlock(D3DSBT_ALL, &saved);
    shader_->bind(device);
    set_vs_matrix(device, 0, view_proj);  // Weltmatrix 0x78bcb0 = Einheit
    device->SetFVF(kParticleFvf);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);  // 0x4041ea
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    for (const ParticleBatch& b : batches) {
        bind_texture(device, b.def->texture_hash, true);
        const size_t quads = b.vertices.size() / 4;
        for (size_t first = 0; first < quads; first += kQuadsPerDraw) {
            const size_t n = (std::min)(kQuadsPerDraw, quads - first);
            device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, UINT(n * 4), UINT(n * 2), indices_.data(),
                                           D3DFMT_INDEX16, b.vertices.data() + first * 4, sizeof(ParticleVertex));
        }
    }
    if (saved) {
        saved->Apply();
        saved->Release();
    }
}

void EffectsRenderer::draw_flares(IDirect3DDevice9* device, const std::vector<FlareQuad>& quads,
                                  const Mat4& view_proj) {
    if (quads.empty()) return;
    IDirect3DStateBlock9* saved = nullptr;
    device->CreateStateBlock(D3DSBT_ALL, &saved);
    shader_->bind(device);
    set_vs_matrix(device, 0, view_proj);
    device->SetFVF(kParticleFvf);
    device->SetRenderState(D3DRS_ZENABLE, TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);  // durchsichtig: 0x40f3d0 schreibt keine Tiefe
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    device->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    device->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
    for (const FlareQuad& q : quads) {
        bind_texture(device, kFlareTextureHashes[size_t(q.texture)], false);
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 4, 2, indices_.data(), D3DFMT_INDEX16, q.corners.data(),
                                       sizeof(ParticleVertex));
    }
    if (saved) {
        saved->Apply();
        saved->Release();
    }
}
#else
render::Pipeline* EffectsRenderer::pipeline_for(bool blend_enabled, bool additive, bool alpha_test) {
    const int blend = !blend_enabled ? 0 : (additive ? 2 : 1);
    return pipelines_[blend][alpha_test ? 1 : 0].get();
}

void EffectsRenderer::bind_texture(render::Device* device, uint32_t hash, bool force_blend) {
    const TextureMaterial* m = material(hash);
    const TextureBlend blend = m ? m->blend : TextureBlend::None;
    const bool blend_enabled = force_blend || blend != TextureBlend::None;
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
        bind_texture(device, b.def->texture_hash, true);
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
        bind_texture(device, kFlareTextureHashes[texture], false);
        for (size_t first = 0; first < count; first += kQuadsPerDraw) {
            const size_t n = (std::min)(kQuadsPerDraw, count - first);
            device->draw_indexed_immediate(render::PrimitiveTopology::TriangleList, uint32_t(n * 4),
                                           vertices.data() + first * 4, sizeof(ParticleVertex), indices_.data(),
                                           uint32_t(n * 6), false);
        }
    }
    device->restore_state(saved);
}
#endif

}  // namespace nfsu::fx
