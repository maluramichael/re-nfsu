#include "scene/rear_view.h"

#include "gfx/texture_cache.h"
#include "scene/camera_cubic_mover.h"
#include "scene/camera_view.h"
#ifdef _WIN32
#include "gfx/screen_states.h"
#else
#include "gfx/native_render.h"
#endif

namespace nfsu {
namespace {

constexpr float kEyeHeight = 0.5f;           // [0x705b34], added to the view's y (down) at 0x485456
constexpr float kNear = 0.75f;               // [0x6b6cbc]
constexpr float kFar = 192.0f;               // [0x6b6cc0]
constexpr uint32_t kFrameHash = 0x0000dbd4;  // string_hash("RVM"), 0x408610
constexpr uint32_t kMaskHash = 0xcf29d0df;   // string_hash("RVM_MASK")

// HUD pass 0x409eff..0x409f6a, 640 x 480: x 440 is the left edge of the target (u = 0), so the picture is mirrored.
constexpr float kLeft = 200, kTop = 15, kRight = 440, kBottom = 95;

Vec3 row(const Mat4& m, int i) {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

#ifdef _WIN32
struct Vertex {
    float x, y, z, rhw;
    D3DCOLOR color;
    float u, v;
};
constexpr DWORD kFvf = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

struct Quad {
    float x0, y0, x1, y1;
    D3DCOLOR color;  // 0x80 = 1.0, the draw doubles it
    bool flipped;    // u runs from right to left
};

void draw_quad(IDirect3DDevice9* d, IDirect3DTexture9* texture, const Quad& q) {
    const float u0 = q.flipped ? 1.0f : 0.0f, u1 = 1.0f - u0;
    const Vertex v[4] = {{q.x0, q.y0, 0, 1, q.color, u0, 0},
                         {q.x1, q.y0, 0, 1, q.color, u1, 0},
                         {q.x1, q.y1, 0, 1, q.color, u1, 1},
                         {q.x0, q.y1, 0, 1, q.color, u0, 1}};
    d->SetTexture(0, texture);
    d->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, v, sizeof(Vertex));
}

void restore_states(IDirect3DDevice9* d) {
    d->SetTexture(0, nullptr);
    d->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
    d->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    d->SetSamplerState(0, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    d->SetSamplerState(0, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    d->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
}
#else
struct Quad {
    float x0, y0, x1, y1;
    uint32_t color;
    bool flipped;
};

gfx::SpriteVertex sprite_vertex(float x, float y, uint32_t color, float u, float v) {
    return gfx::SpriteVertex{x, y, 0, 1, color, u, v};
}

void native_draw_quad(gfx::SpriteRenderer& sprite, render::Texture* texture, const Quad& q) {
    const float u0 = q.flipped ? 1.0f : 0.0f, u1 = 1.0f - u0;
    const gfx::SpriteVertex v[4] = {
        sprite_vertex(q.x0, q.y0, q.color, u0, 0), sprite_vertex(q.x1, q.y0, q.color, u1, 0),
        sprite_vertex(q.x1, q.y1, q.color, u1, 1), sprite_vertex(q.x0, q.y1, q.color, u0, 1)};
    const render::SamplerDesc sampler = gfx::clamp_sampler(render::Filter::Linear);
    sprite.draw(texture, sampler, v, 4, render::PrimitiveTopology::TriangleFan);
}
#endif

}  // namespace

bool rear_view_shown(const RearViewState& s) {
    return s.option && !is_chase_pov(s.pov) && !s.look_back && !s.special_camera && !s.drift && !s.race_over;
}

Vec3 rear_view_eye(const Mat4& car) {
    return row(car, 3) + normalize(row(car, 2)) * kEyeHeight;
}

Mat4 rear_view_matrix(const Mat4& car) {
    const Vec3 eye = rear_view_eye(car);
    return Mat4::look_at(eye, eye - normalize(row(car, 0)), normalize(row(car, 2)));
}

Mat4 rear_view_projection() {
    ProjectionAngles a;
    a.half_x = kRearViewFov / 2;
    a.half_y = int(kRearViewFov * kRearViewHeight / kRearViewWidth / 2);
    return projection_from_angles(a, kNear, kFar);
}

#ifdef _WIN32
bool RearViewMirror::ensure_target(GfxDevice* d) {
    if (texture_) return true;
    if (failed_) return false;
    failed_ = FAILED(d->CreateTexture(kRearViewWidth, kRearViewHeight, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                      D3DPOOL_DEFAULT, texture_.put(), nullptr)) ||
              FAILED(texture_->GetSurfaceLevel(0, surface_.put())) ||
              FAILED(d->CreateDepthStencilSurface(kRearViewWidth, kRearViewHeight, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0,
                                                  TRUE, depth_.put(), nullptr));
    if (failed_) release_device_resources();
    return !failed_;
}

bool RearViewMirror::begin(GfxDevice* d) {
    if (!ensure_target(d)) return false;
    d->GetRenderTarget(0, old_target_.put());
    d->GetDepthStencilSurface(old_depth_.put());
    d->GetViewport(&old_viewport_);
    d->SetRenderTarget(0, surface_.get());
    d->SetDepthStencilSurface(depth_.get());
    const D3DVIEWPORT9 vp = {0, 0, kRearViewWidth, kRearViewHeight, 0.0f, 1.0f};
    d->SetViewport(&vp);
    d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff000000, 1.0f, 0);
    return true;
}

void RearViewMirror::finish(GfxDevice* d, const TextureCache& textures) {
    // 0x409800: the corners of the target without the half pixel, vertex colour 0xffffffff, so frame and mask come
    // out twice as strong as their texels (the thin blue frame).
    const Quad whole = {0, 0, float(kRearViewWidth), float(kRearViewHeight), 0xffffffff, false};
    set_screen_states(d, D3DTOP_MODULATE2X);  // world.efx (0x409180)
    d->SetFVF(kFvf);
    if (textures.contains(kFrameHash)) draw_quad(d, textures.find(kFrameHash), whole);
    // 0x40983a: only the alpha of the target takes the mask, unblended (ONE, ZERO).
    d->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    d->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_ALPHA);
    if (textures.contains(kMaskHash)) draw_quad(d, textures.find(kMaskHash), whole);
    d->SetRenderState(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_RED | D3DCOLORWRITEENABLE_GREEN |
                                                  D3DCOLORWRITEENABLE_BLUE | D3DCOLORWRITEENABLE_ALPHA);
    restore_states(d);

    d->SetRenderTarget(0, old_target_.get());
    d->SetDepthStencilSurface(old_depth_.get());
    d->SetViewport(&old_viewport_);
    old_target_.reset();
    old_depth_.reset();
}

void RearViewMirror::composite(GfxDevice* d, const ScreenRect& ui) const {
    if (!texture_) return;
    const float sx = ui.w / kVirtualWidth, sy = ui.h / kVirtualHeight;
    set_screen_states(d, D3DTOP_MODULATE2X);
    d->SetFVF(kFvf);
    draw_quad(d, texture_.get(),
              {ui.x + kLeft * sx - 0.5f, ui.y + kTop * sy - 0.5f, ui.x + kRight * sx - 0.5f, ui.y + kBottom * sy - 0.5f,
               0x80808080, true});
    restore_states(d);
}

void RearViewMirror::release_device_resources() {
    surface_.reset();
    depth_.reset();
    texture_.reset();
    old_target_.reset();
    old_depth_.reset();
}
#else
bool RearViewMirror::ensure_target(GfxDevice* d) {
    if (texture_) return true;
    if (failed_) return false;
    render::TextureDesc cd;
    cd.width = uint32_t(kRearViewWidth);
    cd.height = uint32_t(kRearViewHeight);
    cd.mip_levels = 1;
    cd.format = render::Format::RGBA8;
    cd.render_target = true;
    texture_ = d->create_texture(cd);
    render::TextureDesc dd;
    dd.width = uint32_t(kRearViewWidth);
    dd.height = uint32_t(kRearViewHeight);
    dd.mip_levels = 1;
    dd.format = render::Format::Depth24Stencil8;
    dd.render_target = true;
    depth_ = d->create_texture(dd);
    if (!texture_ || !depth_) {
        failed_ = true;
        release_device_resources();
        return false;
    }
    target_ = d->create_render_target(texture_.get(), 0, depth_.get());
    if (!target_) {
        failed_ = true;
        release_device_resources();
        return false;
    }
    return true;
}

bool RearViewMirror::begin(GfxDevice* d) {
    if (!ensure_target(d)) return false;
    saved_ = d->save_state();
    saved_valid_ = true;
    d->set_render_target(target_.get());
    d->set_viewport({0, 0, kRearViewWidth, kRearViewHeight});
    d->clear(true, true, true, 0xff000000, 1.0, 0);
    return true;
}

void RearViewMirror::finish(GfxDevice* d, const TextureCache& textures) {
    if (!frame_sprite_) frame_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    if (!mask_sprite_)
        mask_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, false, gfx::SpriteMode::Modulate2x,
                                                             render::ColorMask{false, false, false, true});
    const Quad whole = {0, 0, float(kRearViewWidth), float(kRearViewHeight), 0xffffffffu, false};
    if (textures.contains(kFrameHash)) native_draw_quad(*frame_sprite_, textures.find(kFrameHash), whole);
    if (textures.contains(kMaskHash)) native_draw_quad(*mask_sprite_, textures.find(kMaskHash), whole);
    if (saved_valid_) d->restore_state(saved_);
    saved_valid_ = false;
}

void RearViewMirror::composite(GfxDevice* d, const ScreenRect& ui) const {
    if (!texture_) return;
    if (!composite_sprite_)
        composite_sprite_ = std::make_unique<gfx::SpriteRenderer>(*d, true, gfx::SpriteMode::Modulate2x);
    const float sx = ui.w / kVirtualWidth, sy = ui.h / kVirtualHeight;
    const render::StateSnapshot saved = d->save_state();
    native_draw_quad(*composite_sprite_, texture_.get(),
                     {ui.x + kLeft * sx - 0.5f, ui.y + kTop * sy - 0.5f, ui.x + kRight * sx - 0.5f,
                      ui.y + kBottom * sy - 0.5f, 0x80808080u, true});
    d->restore_state(saved);
}

void RearViewMirror::release_device_resources() {
    target_.reset();
    depth_.reset();
    texture_.reset();
    frame_sprite_.reset();
    mask_sprite_.reset();
    composite_sprite_.reset();
    saved_valid_ = false;
}
#endif

}  // namespace nfsu
