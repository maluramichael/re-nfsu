#include "fx/post_process.h"

#include <algorithm>
#include <cstddef>

#include "core/log.h"
#include "gfx/native_render.h"
#include "platform/os.h"
#include "shaders/filter_ps.h"
#include "shaders/filter_vs.h"

namespace nfsu::fx {
namespace {
constexpr float kByteToWeight = 1.0f / 255.0f;
constexpr DWORD kStreakFade = 0x008296b4;  // 0x409bca: D3DRS_BLENDFACTOR of the fading pass
constexpr float kStreakStep = 1.0f / 60.0f;
}  // namespace

PostProcessGl::PostProcessGl(GfxDevice* device)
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

PostProcessGl::~PostProcessGl() = default;

void PostProcessGl::release() {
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

bool PostProcessGl::create_targets(int width, int height) {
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

bool PostProcessGl::begin_scene_target(uint32_t clear_argb) {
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

void PostProcessGl::run_pass_pipeline(render::RenderTarget* target, render::Texture* const textures[4],
                                      const float weights[4][4], const FilterQuad& quad, render::Pipeline* pipeline) {
    device_->set_render_target(target);
    device_->set_viewport({0, 0, target->width(), target->height()});
    device_->bind_pipeline(pipeline);
    params_->update(0, &weights[0][0], sizeof(float) * 16);
    device_->set_constant_buffer(0, params_.get());
    for (uint32_t s = 0; s < 4; ++s) device_->set_texture(s, textures[s], sampler_);
    device_->draw_immediate(render::PrimitiveTopology::TriangleFan, 4, quad.data(), sizeof(FilterVertex));
}

void PostProcessGl::run_pass(render::RenderTarget* target, render::Texture* const textures[4],
                             const float weights[4][4], const FilterQuad& quad, bool blend) {
    run_pass_pipeline(target, textures, weights, quad, blend ? filter_blend_.get() : filter_opaque_.get());
}

void PostProcessGl::draw_full_screen(render::RenderTarget* target, render::Texture* source,
                                     render::Pipeline* pipeline) {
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

void PostProcessGl::fade_light_streaks(float dt) {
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

void PostProcessGl::draw_into_streaks(const std::function<void()>& draw_flares) {
    if (!scene_ || !streak_step_) return;
    const render::StateSnapshot saved = device_->save_state();
    device_->set_render_target(streak_surface_.get());
    device_->set_viewport({0, 0, width_, height_});
    draw_flares();
    device_->restore_state(saved);
}

void PostProcessGl::add_light_streaks() {
    if (scene_) draw_full_screen(scene_surface_.get(), streak_.get(), filter_add_.get());
}

void PostProcessGl::apply_speed_blur(const SpeedBlurFrame& frame) {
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

void PostProcessGl::apply_post() {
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
}  // namespace nfsu::fx
