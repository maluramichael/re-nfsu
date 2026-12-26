#include "fx/effects_renderer.h"

#include <algorithm>
#include <cstddef>

#include "gfx/shader.h"
#include "platform/os.h"
#include "shaders/particle_ps.h"
#include "shaders/particle_vs.h"

namespace nfsu::fx {
namespace {

constexpr size_t kQuadsPerDraw = 300;  // 0x40484b: alle 300 Vierecke ein Aufruf
constexpr DWORD kParticleFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1;

}  // namespace

void EffectsRenderer::init_backend(GfxDevice* device) {
    shader_ = std::make_unique<ShaderProgram>(device, g_particle_vs, g_particle_ps);
}

void EffectsRenderer::bind_texture(IDirect3DDevice9* device, uint32_t hash, Blending blending) {
    device->SetTexture(0, textures_.find(hash));
    const TextureMaterial* m = material(hash);
    const TextureBlend blend = m ? m->blend : TextureBlend::None;
    // 0x40f3d0 -> RenderState_SetTranslucency 0x410550: 1 -> SRCALPHA/INVSRCALPHA, 2 -> SRCALPHA/ONE.
    device->SetRenderState(D3DRS_ALPHABLENDENABLE,
                           (blending == Blending::Always || blend != TextureBlend::None) ? TRUE : FALSE);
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
        bind_texture(device, b.def->texture_hash, Blending::Always);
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
        bind_texture(device, kFlareTextureHashes[size_t(q.texture)], Blending::FromTexture);
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 4, 2, indices_.data(), D3DFMT_INDEX16, q.corners.data(),
                                       sizeof(ParticleVertex));
    }
    if (saved) {
        saved->Apply();
        saved->Release();
    }
}
}  // namespace nfsu::fx
