#include "hud/hud_renderer.h"

#include "gfx/screen_states.h"
#include "platform/os.h"

namespace nfsu::hud {
namespace {

constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

}  // namespace

void HudRenderer::draw_quads(const std::vector<detail::Quad>& quads) {
    using detail::Quad;
    using detail::Vertex;
    IDirect3DDevice9* d = device_;
    set_screen_states(d, D3DTOP_MODULATE);
    d->SetFVF(kFvf);
    // Vierecke mit gleicher Textur in einer Dreiecksliste zeichnen: gleiche Dreiecke in gleicher
    // Reihenfolge, aber ein Zeichenaufruf statt einem je Viereck.
    std::vector<Vertex> batch;
    batch.reserve(quads.size() * 6);
    GfxTexture* batch_texture = nullptr;
    auto flush = [&]() {
        if (batch.empty()) return;
        d->SetTexture(0, batch_texture);
        d->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch.size() / 3), batch.data(), sizeof(Vertex));
        batch.clear();
    };
    for (const Quad& q : quads) {
        if (q.texture != batch_texture) {
            flush();
            batch_texture = q.texture;
        }
        batch.insert(batch.end(), {q.v[0], q.v[1], q.v[2], q.v[0], q.v[2], q.v[3]});
    }
    flush();
    d->SetTexture(0, nullptr);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    d->SetRenderState(D3DRS_CULLMODE, D3DCULL_CCW);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}

}  // namespace nfsu::hud
