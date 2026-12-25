#include "gfx/border_fill.h"

#include <cmath>
#include <vector>

#include "core/log.h"
#include "gfx/color.h"
#include "platform/os.h"
#if !NFSU_D3D9
#include "gfx/native_render.h"
#include "gfx/native_sprite.h"
#endif

namespace nfsu {
namespace {
// Zwei Stufen statt einer: ein Schritt 1280 -> 32 mit linearem Filter tastet nur jedes 40. Pixel ab und flimmert.
constexpr UINT kMidW = 160, kMidH = 120, kSmallW = 32, kSmallH = 24;
constexpr uint32_t kDarken = color_xrgb(96, 96, 96);  // eigene Festlegung: Rand deutlich dunkler als das Bild

#if NFSU_D3D9
struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;
#else
using Vertex = gfx::SpriteVertex;
#endif

// Bis zu vier Streifen um inner (links, rechts, oben, unten), geschnitten auf den Schirm.
std::vector<RECT> strips(const ScreenRect& inner, int w, int h) {
    const LONG l = LONG(std::lround(inner.x)), t = LONG(std::lround(inner.y));
    const LONG r = LONG(std::lround(inner.x + inner.w)), b = LONG(std::lround(inner.y + inner.h));
    std::vector<RECT> out;
    auto add = [&](LONG x0, LONG y0, LONG x1, LONG y1) {
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > w) x1 = w;
        if (y1 > h) y1 = h;
        if (x1 > x0 && y1 > y0) out.push_back({x0, y0, x1, y1});
    };
    add(0, 0, l, h);
    add(r, 0, w, h);
    add(l, 0, r, t);
    add(l, b, r, h);
    return out;
}
}  // namespace

#if !NFSU_D3D9
namespace {

render::Texture* create_color_target(render::Device* device, uint32_t w, uint32_t h) {
    render::TextureDesc desc;
    desc.width = w;
    desc.height = h;
    desc.format = render::Format::BGRX8;
    desc.render_target = true;
    auto tex = device->create_texture(desc);
    return tex.release();
}

void fill_full_quad(gfx::SpriteVertex* q, float w, float h, float u0, float v0, float u1, float v1, uint32_t color) {
    q[0] = {-0.5f, -0.5f, 0.0f, 1.0f, color, u0, v0};
    q[1] = {w - 0.5f, -0.5f, 0.0f, 1.0f, color, u1, v0};
    q[2] = {w - 0.5f, h - 0.5f, 0.0f, 1.0f, color, u1, v1};
    q[3] = {-0.5f, h - 0.5f, 0.0f, 1.0f, color, u0, v1};
}

}  // namespace

BorderFill::BorderFill(GfxDevice* device) : device_(device) {}

BorderFill::~BorderFill() = default;

void BorderFill::release() {
    mid_rt_.reset();
    small_rt_.reset();
    mid_.reset();
    small_.reset();
    sprite_.reset();
    copy_.reset();
}

bool BorderFill::create_targets() {
    mid_.reset(create_color_target(device_, kMidW, kMidH));
    small_.reset(create_color_target(device_, kSmallW, kSmallH));
    if (!mid_ || !small_) {
        release();
        return false;
    }
    mid_rt_ = device_->create_render_target(mid_.get());
    small_rt_ = device_->create_render_target(small_.get());
    if (!mid_rt_ || !small_rt_) {
        release();
        return false;
    }
    if (!sprite_) sprite_ = std::make_unique<gfx::SpriteRenderer>(*device_, false, gfx::SpriteMode::Modulate);
    if (!copy_) copy_ = std::make_unique<gfx::SpriteRenderer>(*device_, false, gfx::SpriteMode::Texture);
    return true;
}

void BorderFill::draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur) {
    const std::vector<RECT> rects = strips(inner, screen_w, screen_h);
    if (rects.empty()) return;
    const render::StateSnapshot saved = device_->save_state();
    device_->set_render_target(device_->back_buffer_target());
    device_->set_viewport({0, 0, screen_w, screen_h});

    if (blur && !failed_ && !small_ && !create_targets()) {
        failed_ = true;
        log_line("Ränder: Render-Targets nicht anlegbar, schwarz statt unscharf");
    }
    render::Texture* back = device_->back_buffer_target()->color_texture();
    if (!blur || failed_ || !back) {
        device_->set_scissor_enabled(true);
        for (const RECT& r : rects) {
            device_->set_scissor(r.left, r.top, r.right - r.left, r.bottom - r.top);
            device_->clear(true, false, false, color_xrgb(0, 0, 0));
        }
        device_->restore_state(saved);
        return;
    }
    // Sichtbarer Teil der Oberfläche -> 160x120 -> 32x24, je linear gefiltert.
    RECT src = {LONG(std::lround(inner.x)), LONG(std::lround(inner.y)), LONG(std::lround(inner.x + inner.w)),
                LONG(std::lround(inner.y + inner.h))};
    if (src.left < 0) src.left = 0;
    if (src.top < 0) src.top = 0;
    if (src.right > screen_w) src.right = screen_w;
    if (src.bottom > screen_h) src.bottom = screen_h;
    const render::SamplerDesc linear = gfx::clamp_sampler(render::Filter::Linear);
    const uint32_t white = 0xffffffffu;
    gfx::SpriteVertex q[4];
    device_->set_scissor_enabled(false);

    device_->set_render_target(mid_rt_.get());
    device_->set_viewport({0, 0, int(kMidW), int(kMidH)});
    fill_full_quad(q, float(kMidW), float(kMidH), float(src.left) / float(screen_w), float(src.top) / float(screen_h),
                   float(src.right) / float(screen_w), float(src.bottom) / float(screen_h), white);
    copy_->draw(back, linear, q, 4, render::PrimitiveTopology::TriangleFan);

    device_->set_render_target(small_rt_.get());
    device_->set_viewport({0, 0, int(kSmallW), int(kSmallH)});
    fill_full_quad(q, float(kSmallW), float(kSmallH), 0.0f, 0.0f, 1.0f, 1.0f, white);
    copy_->draw(mid_.get(), linear, q, 4, render::PrimitiveTopology::TriangleFan);

    device_->set_render_target(device_->back_buffer_target());
    device_->set_viewport({0, 0, screen_w, screen_h});
    for (const RECT& r : rects) {
        auto vert = [&](LONG x, LONG y) {
            return Vertex{float(x) - 0.5f,           float(y) - 0.5f, 0, 1, kDarken, float(x) / float(screen_w),
                          float(y) / float(screen_h)};
        };
        const Vertex quad[4] = {vert(r.left, r.top), vert(r.right, r.top), vert(r.right, r.bottom),
                                vert(r.left, r.bottom)};
        sprite_->draw(small_.get(), linear, quad, 4, render::PrimitiveTopology::TriangleFan);
    }
    device_->restore_state(saved);
}
#else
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
        if (FAILED(device_->CreateTexture(i ? kSmallW : kMidW, i ? kSmallH : kMidH, 1, D3DUSAGE_RENDERTARGET,
                                          D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, tex.put(), nullptr)) ||
            FAILED(tex->GetSurfaceLevel(0, surf.put()))) {
            release();
            return false;
        }
    }
    return true;
}

void BorderFill::draw(const ScreenRect& inner, int screen_w, int screen_h, bool blur) {
    const std::vector<RECT> rects = strips(inner, screen_w, screen_h);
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
            return Vertex{float(x) - 0.5f,           float(y) - 0.5f, 0, 1, kDarken, float(x) / float(screen_w),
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
#endif

}  // namespace nfsu
