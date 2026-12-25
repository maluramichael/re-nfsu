#include "fx/post_process.h"

#include <algorithm>
#include <cstddef>

#include "core/log.h"
#if NFSU_D3D9
#include "gfx/shader.h"
#else
#include "gfx/native_render.h"
#endif
#include "platform/os.h"
#include "shaders/filter_ps.h"
#include "shaders/filter_vs.h"

namespace nfsu::fx {
namespace {

// Gewicht aus dem Farbbyte wie 0x40d6e0: Byte * (1/255) (0x6cc970).
constexpr float kByteToWeight = 1.0f / 255.0f;
constexpr DWORD kStreakFade = 0x008296b4;  // 0x409bca: D3DRS_BLENDFACTOR of the fading pass
constexpr float kStreakStep = 1.0f / 60.0f;

#if NFSU_D3D9
constexpr DWORD kFilterFvf = D3DFVF_XYZ | D3DFVF_DIFFUSE | D3DFVF_TEX4;
#endif

}  // namespace

#if NFSU_D3D9
PostProcess::PostProcess(GfxDevice* device) : device_(device) {
    filter_ = std::make_unique<ShaderProgram>(device, g_filter_vs, g_filter_ps);
}

PostProcess::~PostProcess() = default;

void PostProcess::release() {
    scene_.reset();
    scene_surface_.reset();
    for (int i = 0; i < 2; ++i) {
        blur_[i].reset();
        blur_surface_[i].reset();
    }
    back_buffer_.reset();
    streak_.reset();
    streak_surface_.reset();
    width_ = height_ = 0;
}

bool PostProcess::create_targets(UINT width, UINT height) {
    release();
    // SceneRTCreate 0x40a890: Fenstergröße, Format [0x702a80] = 21 (A8R8G8B8), eine Stufe, RENDERTARGET.
    if (FAILED(device_->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                      scene_.put(), nullptr)) ||
        FAILED(scene_->GetSurfaceLevel(0, scene_surface_.put()))) {
        release();
        return false;
    }
    // BlurCreateRTs 0x40cb80: [0x702a2c] = Breite / 2, [0x702a30] = Höhe / 2 (Ganzzahl), Format [0x702a28] = 21.
    for (int i = 0; i < 2; ++i) {
        if (FAILED(device_->CreateTexture(width / 2, height / 2, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8,
                                          D3DPOOL_DEFAULT, blur_[i].put(), nullptr)) ||
            FAILED(blur_[i]->GetSurfaceLevel(0, blur_surface_[i].put()))) {
            release();
            return false;
        }
    }
    // 0x40cb80 with LIGHTSTREAKS: full size, format [0x702a34] = 21, cleared once.
    if (FAILED(device_->CreateTexture(width, height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT,
                                      streak_.put(), nullptr)) ||
        FAILED(streak_->GetSurfaceLevel(0, streak_surface_.put()))) {
        release();
        return false;
    }
    device_->SetRenderTarget(0, streak_surface_.get());
    device_->Clear(0, nullptr, D3DCLEAR_TARGET, 0, 1.0f, 0);
    width_ = width;
    height_ = height;
    log_line("Effekte: Szenenziel %ux%u, Unschärfeziele %ux%u (A8R8G8B8)", width, height, width / 2, height / 2);
    return true;
}

bool PostProcess::begin_scene_target(uint32_t clear_argb) {
    ComPtr<IDirect3DSurface9> back;
    if (FAILED(device_->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()))) return false;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);
    if (!scene_ || desc.Width != width_ || desc.Height != height_) {
        if (failed_) return false;
        if (!create_targets(desc.Width, desc.Height)) {
            failed_ = true;
            log_line("Effekte: Render-Targets nicht anlegbar, zeichne ohne Nachbearbeitung");
            return false;
        }
    }
    back_buffer_ = back;
    device_->SetRenderTarget(0, scene_surface_.get());
    // 0x40a890 löscht das neue Ziel einmal; im Bild löscht SceneRTSelect 0x40abd0 Farbe und Tiefe.
    device_->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, clear_argb, 1.0f, 0);
    return true;
}

void PostProcess::run_pass(IDirect3DSurface9* target, IDirect3DTexture9* const textures[4], const float weights[4][4],
                           const FilterQuad& quad, bool blend, DWORD src_blend, DWORD dest_blend) {
    device_->SetRenderTarget(0, target);  // setzt auch den Viewport auf das ganze Ziel
    // Zustände des Passes aus filter.efx und der Basiswerte, die das Spiel davor setzt.
    device_->SetRenderState(D3DRS_ZENABLE, FALSE);
    device_->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device_->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device_->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device_->SetRenderState(D3DRS_FOGENABLE, FALSE);
    device_->SetRenderState(D3DRS_ALPHABLENDENABLE, blend ? TRUE : FALSE);
    if (blend) {
        device_->SetRenderState(D3DRS_SRCBLEND, src_blend);
        device_->SetRenderState(D3DRS_DESTBLEND, dest_blend);
    }
    for (DWORD s = 0; s < 4; ++s) {
        device_->SetTexture(s, textures[s]);
        device_->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        device_->SetSamplerState(s, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        device_->SetSamplerState(s, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        device_->SetSamplerState(s, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    }
    filter_->bind(device_);
    device_->SetPixelShaderConstantF(0, &weights[0][0], 4);
    device_->SetFVF(kFilterFvf);
    device_->DrawPrimitiveUP(D3DPT_TRIANGLEFAN, 2, quad.data(), sizeof(FilterVertex));
}

void PostProcess::apply_speed_blur(const SpeedBlurFrame& frame) {
    if (!scene_ || !frame.active) return;
    IDirect3DStateBlock9* saved = nullptr;
    device_->CreateStateBlock(D3DSBT_ALL, &saved);
    D3DVIEWPORT9 viewport;
    device_->GetViewport(&viewport);

    float quarter[4][4];
    for (auto& w : quarter)
        for (float& c : w) c = 0.25f;  // Tabelle 0x7024b8 bzw. 0x3e800000 in 0x40cf90..0x40cfa8

    // 1. BlurDownsample4Tap 0x40d370: Szene -> A (halbe Größe).
    IDirect3DTexture9* const from_scene[4] = {scene_.get(), scene_.get(), scene_.get(), scene_.get()};
    run_pass(blur_surface_[0].get(), from_scene, quarter, downsample_quad(width_, height_), false, 0, 0);
    // 2. BlurStreakPass4Tap 0x40d090: A -> B mit v * s.
    IDirect3DTexture9* const from_a[4] = {blur_[0].get(), blur_[0].get(), blur_[0].get(), blur_[0].get()};
    run_pass(blur_surface_[1].get(), from_a, quarter, streak_quad(frame.pass1), false, 0, 0);
    // 3. Derselbe Durchgang mit 4 v: B -> A.
    IDirect3DTexture9* const from_b[4] = {blur_[1].get(), blur_[1].get(), blur_[1].get(), blur_[1].get()};
    run_pass(blur_surface_[0].get(), from_b, quarter, streak_quad(frame.pass2), false, 0, 0);
    // 4. BlurComposite 0x40d6e0(1, A, Farbe 0xffffffff, Mischen an, 0xe, 0xf) ins Szenenziel:
    //    Ergebnis = A * w + Szene * (1 - w), w aus D3DRS_BLENDFACTOR (0x40d050).
    const DWORD b = frame.blend;
    device_->SetRenderState(D3DRS_BLENDFACTOR, b | (b << 8) | (b << 16) | (b << 24));
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    IDirect3DTexture9* const composite[4] = {blur_[0].get(), blur_[0].get(), blur_[0].get(), blur_[0].get()};
    run_pass(scene_surface_.get(), composite, one, base_filter_quad(), true, D3DBLEND_BLENDFACTOR,
             D3DBLEND_INVBLENDFACTOR);
    ++blur_passes_;

    // Wie das Spiel am Ende jedes Durchgangs: Ziel und Viewport des aktuellen Eintrags zurück.
    device_->SetRenderTarget(0, scene_surface_.get());
    if (saved) {
        saved->Apply();
        saved->Release();
    }
    device_->SetViewport(&viewport);
}

void PostProcess::fade_light_streaks(float dt) {
    streak_due_ += dt;
    streak_step_ = scene_ && (streak_reset_ || streak_due_ >= 0.75f * kStreakStep);
    if (!streak_step_) return;
    streak_due_ = std::clamp(streak_due_ - kStreakStep, -0.25f * kStreakStep, kStreakStep);
    // The source is not used (factor ZERO); any texture that is not the target.
    device_->SetRenderState(D3DRS_BLENDFACTOR, streak_reset_ ? 0 : kStreakFade);
    streak_reset_ = false;
    draw_full_screen(streak_surface_.get(), scene_.get(), D3DBLEND_ZERO, D3DBLEND_BLENDFACTOR);
}

void PostProcess::draw_into_streaks(const std::function<void()>& draw_flares) {
    if (!scene_ || !streak_step_) return;
    D3DVIEWPORT9 viewport;
    device_->GetViewport(&viewport);
    device_->SetRenderTarget(0, streak_surface_.get());
    device_->SetViewport(&viewport);
    draw_flares();
    device_->SetRenderTarget(0, scene_surface_.get());
    device_->SetViewport(&viewport);
}

void PostProcess::add_light_streaks() {
    if (scene_) draw_full_screen(scene_surface_.get(), streak_.get(), D3DBLEND_ONE, D3DBLEND_ONE);
}

// One blended full screen pass with weight 1, render state, target and viewport restored afterwards.
void PostProcess::draw_full_screen(IDirect3DSurface9* target, IDirect3DTexture9* source, DWORD src_blend,
                                   DWORD dest_blend) {
    IDirect3DStateBlock9* saved = nullptr;
    device_->CreateStateBlock(D3DSBT_ALL, &saved);
    D3DVIEWPORT9 viewport;
    device_->GetViewport(&viewport);
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    IDirect3DTexture9* const textures[4] = {source, source, source, source};
    run_pass(target, textures, one, base_filter_quad(), true, src_blend, dest_blend);
    device_->SetRenderTarget(0, scene_surface_.get());
    if (saved) {
        saved->Apply();
        saved->Release();
    }
    device_->SetViewport(&viewport);
}

void PostProcess::apply_post() {
    if (!scene_ || !back_buffer_) return;
    IDirect3DStateBlock9* saved = nullptr;
    device_->CreateStateBlock(D3DSBT_ALL, &saved);
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    IDirect3DTexture9* const scene[4] = {scene_.get(), scene_.get(), scene_.get(), scene_.get()};
    // RenderFrame 0x40a6b6: BlurComposite(1, {Szene}, 0xffffffff, Mischen aus, 2, 2) in den Bildpuffer.
    run_pass(back_buffer_.get(), scene, one, base_filter_quad(), false, D3DBLEND_ONE, D3DBLEND_ONE);
    device_->SetRenderTarget(0, back_buffer_.get());
    if (saved) {
        saved->Apply();
        saved->Release();
    }
    back_buffer_.reset();
}
#else
PostProcess::PostProcess(GfxDevice* device)
    : device_(device),
      layout_({{0, 0, offsetof(FilterVertex, x), 3, render::AttributeType::Float, false, 0},
               {6, 0, offsetof(FilterVertex, uv) + 0, 2, render::AttributeType::Float, false, 0},
               {7, 0, offsetof(FilterVertex, uv) + 8, 2, render::AttributeType::Float, false, 0},
               {8, 0, offsetof(FilterVertex, uv) + 16, 2, render::AttributeType::Float, false, 0},
               {9, 0, offsetof(FilterVertex, uv) + 24, 2, render::AttributeType::Float, false, 0}},
              {{0, sizeof(FilterVertex)}}) {
    filter_ = gfx::make_program(
        *device, reinterpret_cast<const char*>(g_filter_vs), reinterpret_cast<const char*>(g_filter_ps),
        {{"a_position", 0}, {"a_texcoord0", 6}, {"a_texcoord1", 7}, {"a_texcoord2", 8}, {"a_texcoord3", 9}},
        {{"FilterParams", 0}}, {{"s0", 0}, {"s1", 1}, {"s2", 2}, {"s3", 3}});
    auto make_pipeline = [&](bool blend, render::BlendFactor src, render::BlendFactor dst) {
        render::PipelineDesc pd;
        pd.program = filter_.get();
        pd.layout = &layout_;
        pd.depth.test = false;
        pd.depth.write = false;
        pd.cull = render::CullMode::None;
        pd.alpha_test = false;
        pd.blend.enabled = blend;
        pd.blend.src = src;
        pd.blend.dst = dst;
        return device->create_pipeline(pd);
    };
    filter_opaque_ = make_pipeline(false, render::BlendFactor::One, render::BlendFactor::Zero);
    filter_blend_ = make_pipeline(true, render::BlendFactor::BlendFactor, render::BlendFactor::InvBlendFactor);
    filter_fade_ = make_pipeline(true, render::BlendFactor::Zero, render::BlendFactor::BlendFactor);
    filter_add_ = make_pipeline(true, render::BlendFactor::One, render::BlendFactor::One);
    params_ = gfx::make_uniform_buffer(*device, sizeof(float) * 16);
    sampler_ = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::None);
}

PostProcess::~PostProcess() = default;

void PostProcess::release() {
    scene_.reset();
    scene_depth_.reset();
    scene_surface_.reset();
    for (int i = 0; i < 2; ++i) {
        blur_[i].reset();
        blur_surface_[i].reset();
    }
    streak_.reset();
    streak_surface_.reset();
    back_buffer_ = nullptr;
    width_ = height_ = 0;
}

bool PostProcess::create_targets(int width, int height) {
    release();
    if (width <= 0 || height <= 0 || width / 2 <= 0 || height / 2 <= 0) return false;
    render::TextureDesc color;
    color.width = uint32_t(width);
    color.height = uint32_t(height);
    color.mip_levels = 1;
    color.format = render::Format::RGBA8;
    color.render_target = true;
    scene_ = device_->create_texture(color);
    render::TextureDesc depth;
    depth.width = uint32_t(width);
    depth.height = uint32_t(height);
    depth.mip_levels = 1;
    depth.format = render::Format::Depth24Stencil8;
    depth.render_target = true;
    scene_depth_ = device_->create_texture(depth);
    scene_surface_ = device_->create_render_target(scene_.get(), 0, scene_depth_.get());
    // BlurCreateRTs 0x40cb80: [0x702a2c] = Breite / 2, [0x702a30] = Höhe / 2 (Ganzzahl), Format [0x702a28] = 21.
    render::TextureDesc blur_desc;
    blur_desc.width = uint32_t(width / 2);
    blur_desc.height = uint32_t(height / 2);
    blur_desc.mip_levels = 1;
    blur_desc.format = render::Format::RGBA8;
    blur_desc.render_target = true;
    for (int i = 0; i < 2; ++i) {
        blur_[i] = device_->create_texture(blur_desc);
        blur_surface_[i] = device_->create_render_target(blur_[i].get());
    }
    streak_ = device_->create_texture(color);
    if (!scene_ || !scene_surface_ || !blur_[0] || !blur_[1] || !blur_surface_[0] || !blur_surface_[1] || !streak_) {
        release();
        return false;
    }
    streak_surface_ = device_->create_render_target(streak_.get());
    if (!streak_surface_) {
        release();
        return false;
    }
    device_->set_render_target(streak_surface_.get());
    device_->set_viewport({0, 0, width, height});
    device_->clear(true, false, false, 0, 1.0, 0);
    width_ = width;
    height_ = height;
    log_line("Effekte: Szenenziel %dx%d, Unschärfeziele %dx%d (A8R8G8B8)", width, height, width / 2, height / 2);
    return true;
}

bool PostProcess::begin_scene_target(uint32_t clear_argb) {
    render::RenderTarget* back = device_->back_buffer_target();
    if (!back) return false;
    const int w = back->width(), h = back->height();
    if (!scene_ || w != width_ || h != height_) {
        if (failed_) return false;
        if (!create_targets(w, h)) {
            failed_ = true;
            log_line("Effekte: Render-Targets nicht anlegbar, zeichne ohne Nachbearbeitung");
            return false;
        }
    }
    back_buffer_ = back;
    device_->set_render_target(scene_surface_.get());
    device_->set_viewport({0, 0, width_, height_});
    // 0x40a890 löscht das neue Ziel einmal; im Bild löscht SceneRTSelect 0x40abd0 Farbe und Tiefe.
    device_->clear(true, true, false, clear_argb, 1.0, 0);
    return true;
}

void PostProcess::run_pass_pipeline(render::RenderTarget* target, render::Texture* const textures[4],
                                    const float weights[4][4], const FilterQuad& quad, render::Pipeline* pipeline) {
    device_->set_render_target(target);
    device_->set_viewport({0, 0, target->width(), target->height()});
    device_->bind_pipeline(pipeline);
    params_->update(0, &weights[0][0], sizeof(float) * 16);
    device_->set_constant_buffer(0, params_.get());
    for (uint32_t s = 0; s < 4; ++s) device_->set_texture(s, textures[s], sampler_);
    device_->draw_immediate(render::PrimitiveTopology::TriangleFan, 4, quad.data(), sizeof(FilterVertex));
}

void PostProcess::run_pass(render::RenderTarget* target, render::Texture* const textures[4], const float weights[4][4],
                           const FilterQuad& quad, bool blend) {
    run_pass_pipeline(target, textures, weights, quad, blend ? filter_blend_.get() : filter_opaque_.get());
}

void PostProcess::draw_full_screen(render::RenderTarget* target, render::Texture* source, render::Pipeline* pipeline) {
    const render::StateSnapshot saved = device_->save_state();
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    render::Texture* const textures[4] = {source, source, source, source};
    run_pass_pipeline(target, textures, one, base_filter_quad(), pipeline);
    device_->restore_state(saved);
    if (scene_surface_) {
        device_->set_render_target(scene_surface_.get());
        device_->set_viewport({0, 0, width_, height_});
    }
}

void PostProcess::fade_light_streaks(float dt) {
    streak_due_ += dt;
    streak_step_ = scene_ && (streak_reset_ || streak_due_ >= 0.75f * kStreakStep);
    if (!streak_step_) return;
    streak_due_ = std::clamp(streak_due_ - kStreakStep, -0.25f * kStreakStep, kStreakStep);
    const uint32_t fade = streak_reset_ ? 0u : kStreakFade;
    device_->set_blend_color(float((fade >> 16) & 0xff) / 255.0f, float((fade >> 8) & 0xff) / 255.0f,
                             float(fade & 0xff) / 255.0f, float((fade >> 24) & 0xff) / 255.0f);
    streak_reset_ = false;
    draw_full_screen(streak_surface_.get(), scene_.get(), filter_fade_.get());
}

void PostProcess::draw_into_streaks(const std::function<void()>& draw_flares) {
    if (!scene_ || !streak_step_) return;
    const render::StateSnapshot saved = device_->save_state();
    device_->set_render_target(streak_surface_.get());
    device_->set_viewport({0, 0, width_, height_});
    draw_flares();
    device_->restore_state(saved);
}

void PostProcess::add_light_streaks() {
    if (scene_) draw_full_screen(scene_surface_.get(), streak_.get(), filter_add_.get());
}

void PostProcess::apply_speed_blur(const SpeedBlurFrame& frame) {
    if (!scene_surface_ || !frame.active) return;
    const render::StateSnapshot saved = device_->save_state();

    float quarter[4][4];
    for (auto& w : quarter)
        for (float& c : w) c = 0.25f;  // Tabelle 0x7024b8 bzw. 0x3e800000 in 0x40cf90..0x40cfa8

    // 1. BlurDownsample4Tap 0x40d370: Szene -> A (halbe Größe).
    render::Texture* const from_scene[4] = {scene_.get(), scene_.get(), scene_.get(), scene_.get()};
    run_pass(blur_surface_[0].get(), from_scene, quarter, downsample_quad(uint32_t(width_), uint32_t(height_)), false);
    // 2. BlurStreakPass4Tap 0x40d090: A -> B mit v * s.
    render::Texture* const from_a[4] = {blur_[0].get(), blur_[0].get(), blur_[0].get(), blur_[0].get()};
    run_pass(blur_surface_[1].get(), from_a, quarter, streak_quad(frame.pass1), false);
    // 3. Derselbe Durchgang mit 4 v: B -> A.
    render::Texture* const from_b[4] = {blur_[1].get(), blur_[1].get(), blur_[1].get(), blur_[1].get()};
    run_pass(blur_surface_[0].get(), from_b, quarter, streak_quad(frame.pass2), false);
    // 4. BlurComposite 0x40d6e0(1, A, Farbe 0xffffffff, Mischen an, 0xe, 0xf) ins Szenenziel:
    //    Ergebnis = A * w + Szene * (1 - w), w aus D3DRS_BLENDFACTOR (0x40d050).
    const float w = float(frame.blend) * kByteToWeight;
    device_->set_blend_color(w, w, w, w);
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    render::Texture* const composite[4] = {blur_[0].get(), blur_[0].get(), blur_[0].get(), blur_[0].get()};
    run_pass(scene_surface_.get(), composite, one, base_filter_quad(), true);
    ++blur_passes_;

    device_->restore_state(saved);
}

void PostProcess::apply_post() {
    if (!scene_surface_ || !back_buffer_) return;
    render::StateSnapshot saved = device_->save_state();
    float one[4][4] = {};
    for (float& c : one[0]) c = 255.0f * kByteToWeight;
    render::Texture* const scene[4] = {scene_.get(), scene_.get(), scene_.get(), scene_.get()};
    // RenderFrame 0x40a6b6: BlurComposite(1, {Szene}, 0xffffffff, Mischen aus, 2, 2) in den Bildpuffer.
    run_pass(back_buffer_, scene, one, base_filter_quad(), false);
    saved.target = back_buffer_;
    saved.viewport = {0, 0, back_buffer_->width(), back_buffer_->height()};
    device_->restore_state(saved);
    back_buffer_ = nullptr;
}
#endif

}  // namespace nfsu::fx
