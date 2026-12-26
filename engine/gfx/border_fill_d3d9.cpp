#include "gfx/border_fill.h"

#include <cmath>
#include <vector>

#include "core/log.h"
#include "gfx/border_fill_detail.h"
#include "gfx/color.h"
#include "platform/os.h"

namespace nfsu {
using detail::kBorderDarken;
using detail::kBorderMidH;
using detail::kBorderMidW;
using detail::kBorderSmallH;
using detail::kBorderSmallW;
namespace {
struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
}  // namespace

BorderFill::BorderFill(GfxDevice* device) : device_(device) {}

void BorderFill::release() {
    mid_surface_.reset();
    small_surface_.reset();
    mid_.reset();
    small_.reset();
}

bool BorderFill::create_targets() {
    for (int i = 0; i < 2; ++i) {
        ComPtr<IDirect3DTexture9>& tex = i ? small_ : mid_;
        ComPtr<IDirect3DSurface9>& surf = i ? small_surface_ : mid_surface_;
        if (FAILED(device_->CreateTexture(i ? kBorderSmallW : kBorderMidW, i ? kBorderSmallH : kBorderMidH, 1,
                                          D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, tex.put(),
                                          nullptr)) ||
            FAILED(tex->GetSurfaceLevel(0, surf.put()))) {
            release();
            return false;
        }
    }
    return true;
}

void BorderFill::draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur) {
    const std::vector<RECT> rects = detail::border_fill_strips(inner, screen_w, screen_h);
    if (rects.empty()) return;
    D3DVIEWPORT9 full = {0, 0, DWORD(screen_w), DWORD(screen_h), 0, 1};
    device_->SetViewport(&full);  // Clear wirkt nur im Viewport

    ComPtr<IDirect3DSurface9> back;
    if (blur && !failed_ && !small_ && !create_targets()) {
        failed_ = true;
        log_line("Ränder: Render-Targets nicht anlegbar, schwarz statt unscharf");
    }
    if (!blur || failed_ || FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()))) {
        device_->Clear(DWORD(rects.size()), reinterpret_cast<const D3DRECT*>(rects.data()), D3DCLEAR_TARGET,
                       D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
        return;
    }
    // Sichtbarer Teil der Oberfläche -> 160x120 -> 32x24, je linear gefiltert.
    RECT src = {LONG(std::lround(inner.x)), LONG(std::lround(inner.y)), LONG(std::lround(inner.x + inner.w)),
                LONG(std::lround(inner.y + inner.h))};
    if (src.left < 0) src.left = 0;
    if (src.top < 0) src.top = 0;
    if (src.right > screen_w) src.right = screen_w;
    if (src.bottom > screen_h) src.bottom = screen_h;
    // Kopien außerhalb der Szene: nicht jeder alte Treiber nimmt StretchRect zwischen BeginScene und EndScene.
    device_->EndScene();
    const bool copied =
        SUCCEEDED(device_->StretchRect(back.get(), &src, mid_surface_.get(), nullptr, D3DTEXF_LINEAR)) &&
        SUCCEEDED(device_->StretchRect(mid_surface_.get(), nullptr, small_surface_.get(), nullptr, D3DTEXF_LINEAR));
    device_->BeginScene();
    if (!copied) {
        device_->Clear(DWORD(rects.size()), reinterpret_cast<const D3DRECT*>(rects.data()), D3DCLEAR_TARGET,
                       D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
        return;
    }

    IDirect3DStateBlock9* saved = nullptr;
    device_->CreateStateBlock(D3DSBT_ALL, &saved);
    device_->SetVertexShader(nullptr);
    device_->SetPixelShader(nullptr);
    device_->SetRenderState(D3DRS_ZENABLE, FALSE);
    device_->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device_->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device_->SetRenderState(D3DRS_LIGHTING, FALSE);
    device_->SetTexture(0, small_.get());
    device_->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    device_->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
    device_->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
    device_->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    device_->SetSamplerState(0, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(0, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    device_->SetSamplerState(0, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    device_->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
    device_->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
    device_->SetFVF(kFvf);
    // Das kleine Bild liegt über dem ganzen Schirm; je Streifen der passende Ausschnitt.
    for (const RECT& r : rects) {
        auto vert = [&](LONG x, LONG y) {
            return Vertex{float(x) - 0.5f,           float(y) - 0.5f, 0, 1, kBorderDarken, float(x) / float(screen_w),
                          float(y) / float(screen_h)};
        };
        const Vertex q[4] = {vert(r.left, r.top), vert(r.right, r.top), vert(r.right, r.bottom),
                             vert(r.left, r.bottom)};
        device_->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, q, sizeof(Vertex));
    }
    device_->SetTexture(0, nullptr);
    if (saved) {
        saved->Apply();
        saved->Release();
    }
}
}  // namespace nfsu
