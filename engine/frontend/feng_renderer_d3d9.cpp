#include "frontend/feng_renderer.h"

#include <algorithm>

#include "platform/os.h"

namespace nfsu::frontend {
namespace {

constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

}  // namespace

void FengRenderer::draw_items(const std::vector<detail::DrawItem>& items, const ScreenRect& screen) {
    using detail::DrawItem;
    using detail::Quad;
    using detail::Vertex;
    IDirect3DDevice9* d = device_;
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    d->SetRenderState(D3DRS_LIGHTING, FALSE);
    d->SetRenderState(D3DRS_FOGENABLE, FALSE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    d->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    d->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    // Einfaches MODULATE mit voller Vertexfarbe. WHITE16X16 hat Texel 0x80808080 (GLOBALB.BUN), die Leisten
    // werden dadurch dunkel. Das passt zur Originaldarstellung: in Caliko06 docs/media/garage.png hat die
    // obere Leiste von MU_HorizontalBrowserBack etwa RGB (15, 51, 68); mit MODULATE2X käme (0, 128, 193).
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
    d->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
    d->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    d->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    d->SetFVF(kFvf);
    // Auf das Rechteck der Oberfläche beschneiden: Die Pakete halten Objekte außerhalb von 640x480 bereit
    // (Platzhalter wie "lay menubar"), die auf einem Breitbild sonst neben dem 4:3-Bild stünden.
    D3DVIEWPORT9 vp;
    d->GetViewport(&vp);
    const RECT clip = {LONG((std::max)(screen.x, float(vp.X))), LONG((std::max)(screen.y, float(vp.Y))),
                       LONG((std::min)(screen.x + screen.w, float(vp.X + vp.Width))),
                       LONG((std::min)(screen.y + screen.h, float(vp.Y + vp.Height)))};
    d->SetScissorRect(&clip);
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE);
    // Vierecke mit gleicher Textur in einer Dreiecksliste zeichnen: gleiche Dreiecke in gleicher
    // Reihenfolge, aber ein Zeichenaufruf statt einem je Viereck.
    std::vector<Vertex> batch;
    GfxTexture* batch_texture = nullptr;
    auto flush = [&]() {
        if (batch.empty()) return;
        d->SetTexture(0, batch_texture);
        d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch.size() / 3), batch.data(), sizeof(Vertex));
        batch.clear();
    };
    for (const DrawItem& item : items) {
        for (const Quad& q : item.quads) {
            if (q.texture != batch_texture) {
                flush();
                batch_texture = q.texture;
            }
            batch.insert(batch.end(), {q.v[0], q.v[1], q.v[2], q.v[0], q.v[2], q.v[3]});
        }
    }
    flush();
    d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    d->SetTexture(0, nullptr);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}

}  // namespace nfsu::frontend
