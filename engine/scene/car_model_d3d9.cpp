#include "scene/car_model.h"

#include "gfx/texture_cache.h"
#include "platform/os.h"
#include "scene/car_model_detail.h"

namespace nfsu {
using car_model_detail::ShadowVertex;

CarScene CarScene::from_device(IDirect3DDevice9* device) {
    CarScene s;
    device->GetTransform(D3DTS_VIEW, reinterpret_cast<D3DMATRIX*>(&s.view));
    device->GetTransform(D3DTS_PROJECTION, reinterpret_cast<D3DMATRIX*>(&s.projection));
    return s;
}

void CarModel::draw_shadow_batch(GfxDevice* device, const TextureCache& textures, const CarScene& scene,
                                 ShadowVertex* v, const uint16_t* idx, bool shadow, bool neon, float up,
                                 uint32_t hash) const {
    const float lift = 0.0f;
    // world.efx (Technik world_fixed): Farbe und Alpha = Textur * Vertexfarbe * 2, Alphablending, ohne Tiefenschreiben.
    DWORD saved[8];
    const D3DRENDERSTATETYPE states[8] = {D3DRS_LIGHTING,        D3DRS_ALPHABLENDENABLE, D3DRS_ZWRITEENABLE,
                                          D3DRS_SRCBLEND,        D3DRS_DESTBLEND,        D3DRS_CULLMODE,
                                          D3DRS_ALPHATESTENABLE, D3DRS_ZENABLE};
    for (int i = 0; i < 8; ++i) device->GetRenderState(states[i], &saved[i]);
    DWORD stage[6];
    const D3DTEXTURESTAGESTATETYPE stage_states[6] = {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2,
                                                      D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2};
    for (int i = 0; i < 6; ++i) device->GetTextureStageState(0, stage_states[i], &stage[i]);
    DWORD addr_u, addr_v;
    device->GetSamplerState(0, D3DSAMP_ADDRESSU, &addr_u);
    device->GetSamplerState(0, D3DSAMP_ADDRESSV, &addr_v);

    const Mat4 identity = Mat4::identity();
    device->SetTransform(D3DTS_WORLD, reinterpret_cast<const D3DMATRIX*>(&identity));
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    // 0x56a130 setzt am Schattentexturobjekt +0x51 = 2 (vermutet Adressmodus CLAMP).
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    if (shadow) {
        device->SetTexture(0, textures.find(hash));
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 16, 18, idx, D3DFMT_INDEX16, v, sizeof(ShadowVertex));
    }
    // Zweiter Durchgang über dasselbe Gitter: Unterbodenlicht (Render 0x56dc30, Schleife über Schatten und Neon).
    const uint32_t glow = neon ? car_neon_argb(neon_, scene.time, up * (1.0f - lift)) : 0;
    if (glow >> 24) {
        for (int i = 0; i < 16; ++i) v[i].color = glow;
        if (neon_.additive) device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE);
        device->SetTexture(0, textures.find(neon_.texture));
        device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, 16, 18, idx, D3DFMT_INDEX16, v, sizeof(ShadowVertex));
    }

    for (int i = 0; i < 8; ++i) device->SetRenderState(states[i], saved[i]);
    for (int i = 0; i < 6; ++i) device->SetTextureStageState(0, stage_states[i], stage[i]);
    device->SetSamplerState(0, D3DSAMP_ADDRESSU, addr_u);
    device->SetSamplerState(0, D3DSAMP_ADDRESSV, addr_v);
}

}  // namespace nfsu
