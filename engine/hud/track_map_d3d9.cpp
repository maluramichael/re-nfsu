#include "hud/track_map.h"

#include <vector>

#include "gfx/color.h"
#include "gfx/texture_cache.h"
#include "platform/os.h"

namespace nfsu::hud {

TrackMapRenderer::TrackMapRenderer(GfxDevice* device) : device_(device) {}

void TrackMapRenderer::draw(const TrackMapView& view, const HudState& state, const TextureCache& textures,
                            uint32_t map_texture, const ScreenRect& screen) {
    struct Vertex {
        float x, y, z, rhw;
        D3DCOLOR color;
        float u, v;
    };
    const float sx = screen.w / 640.0f, sy = screen.h / 480.0f;
    auto emit = [&](const std::vector<MapVertex>& poly, const uint8_t bgr[3], IDirect3DTexture9* tex) {
        if (poly.size() < 3) return;
        std::vector<Vertex> v(poly.size());
        for (size_t i = 0; i < poly.size(); ++i) {
            const MapVertex& p = poly[i];
            v[i].x = screen.x + p.x * sx - 0.5f;
            v[i].y = screen.y + p.y * sy - 0.5f;
            v[i].z = 0;
            v[i].rhw = p.q;  // perspektivisch richtige Interpolation von u, v (projektive Koordinaten in 0x58f090)
            v[i].color = D3DCOLOR_ARGB(uint8_t(p.alpha), bgr[2], bgr[1], bgr[0]);
            v[i].u = p.uq / p.q;
            v[i].v = p.vq / p.q;
        }
        device_->SetTexture(0, tex);
        device_->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, UINT(v.size() - 2), v.data(), sizeof(Vertex));
    };
    IDirect3DDevice9* d = device_;
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    d->SetVertexShader(nullptr);
    d->SetPixelShader(nullptr);
    // ePoly-Farbe 0x80 gilt als 1.0 (Vorgabe 0x80808080 in 0x40be70): MODULATE2X (vermutet, die Zustände
    // aus 0x40f3d0 / 0x410550 sind nicht gelesen).
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE2X);
    d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE2X);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_POINT);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1);
    const uint8_t grey[3] = {0x80, 0x80, 0x80};
    emit(view.map_polygon(state), grey, textures.find(map_texture));
    for (const MapIcon& icon : view.icons(state)) emit(icon.poly, icon.bgr, textures.find(icon.texture));
    d->SetTexture(0, nullptr);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}
}  // namespace nfsu::hud
