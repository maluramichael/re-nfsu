#include "fx/effects_renderer.h"

#include <algorithm>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/shader.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"

namespace nfsu::fx {
namespace {

constexpr DWORD kParticleFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;
constexpr size_t kQuadsPerDraw = 300;  // 0x40484b: alle 300 Vierecke ein Aufruf

}  // namespace

EffectsRenderer::EffectsRenderer(IDirect3DDevice9* device, const std::string& data_dir) : textures_(device) {
    shader_ = std::make_unique<ShaderProgram>(device, g_particle_vs, g_particle_ps);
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

}  // namespace nfsu::fx
