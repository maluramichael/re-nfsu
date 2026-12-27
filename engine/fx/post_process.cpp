#include "fx/post_process.h"

#include <algorithm>
#include <stdexcept>

#include "core/log.h"
#include "shaders/filter_ps.h"

namespace nfsu::fx {
namespace {
constexpr float kByteToWeight = 1.0f / 255.0f;
// The picture of the first tap alone, with weight 1.
FilterWeights first_tap() {
    FilterWeights w = {};
    std::fill_n(w.begin(), 4, 255.0f * kByteToWeight);
    return w;
}

}  // namespace

PostProcess::PostProcess(GfxDevice* device) : device_(device), passes_(*device, g_filter_ps) {
    if (device->look() == render::Look::Enhanced) glow_ = std::make_unique<Glow>(*device);
}

PostProcess::~PostProcess() = default;

void PostProcess::release_targets() {
    for (gfx::ColorTarget* t : {&scene_, &blur_[0], &blur_[1], &streak_, &scene_ms_, &streak_ms_}) *t = {};
    scene_depth_.reset();
    depth_ms_.reset();
    back_buffer_ = nullptr;
    width_ = height_ = 0;
}

bool PostProcess::create_targets(int width, int height) {
    release_targets();
    if (width / 2 <= 0 || height / 2 <= 0) return false;
    const gfx::SceneFormat format = gfx::scene_format(*device_);
    const render::TextureDesc color = render::target_desc(width, height, format.color);
    scene_depth_ = device_->create_texture(render::target_desc(width, height, render::Format::Depth24Stencil8));
    scene_ = gfx::make_color_target(*device_, color, scene_depth_.get());
    // BlurCreateRTs 0x40cb80: [0x702a2c] = Breite / 2, [0x702a30] = Höhe / 2 (Ganzzahl), Format [0x702a28] = 21.
    const render::TextureDesc half = render::target_desc(width / 2, height / 2, format.color);
    for (gfx::ColorTarget& blur : blur_) blur = gfx::make_color_target(*device_, half, nullptr);
    // With the depth of the scene, as SetRenderTarget keeps it in D3D9: the flares of the trail stay occluded.
    streak_ = gfx::make_color_target(*device_, color, scene_depth_.get());
    if (!scene_.target || !blur_[0].target || !blur_[1].target || !streak_.target) {
        release_targets();
        return false;
    }
    width_ = width;
    height_ = height;
    if (format.samples > 1) create_multisampled(format);
    device_->set_render_target(streak_target());
    device_->clear(render::ClearPlanes::Color, 0);
    log_line("Effekte: Szenenziel %dx%d, Unschärfeziele %dx%d", width, height, width / 2, height / 2);
    return true;
}

// Without the memory for it the scene keeps one sample per pixel.
void PostProcess::create_multisampled(const gfx::SceneFormat& format) {
    try {
        const render::TextureDesc color = render::target_desc(width_, height_, format.color, format.samples);
        depth_ms_ = device_->create_texture(
            render::target_desc(width_, height_, render::Format::Depth24Stencil8, format.samples));
        scene_ms_ = gfx::make_color_target(*device_, color, depth_ms_.get());
        streak_ms_ = gfx::make_color_target(*device_, color, depth_ms_.get());
        log_line("Effects: %u samples per pixel", format.samples);
    } catch (const std::exception& e) {
        scene_ms_ = {};
        streak_ms_ = {};
        depth_ms_.reset();
        log_line("Effects: one sample per pixel (%s)", e.what());
    }
}

render::Texture* PostProcess::read_scene() {
    if (scene_ms_.target) gfx::resolve(*device_, *scene_ms_.target, *scene_.target);
    return scene_.color.get();
}

render::Texture* PostProcess::read_streaks() {
    if (streak_ms_.target) gfx::resolve(*device_, *streak_ms_.target, *streak_.target);
    return streak_.color.get();
}

bool PostProcess::begin_scene_target(uint32_t clear_argb) {
    render::RenderTarget* back = device_->back_buffer_target();
    if (!back) return false;
    const int w = back->width(), h = back->height();
    if (!scene_.target || w != width_ || h != height_) {
        if (failed_) return false;
        if (!create_targets(w, h)) {
            failed_ = true;
            log_line("Effekte: Render-Targets nicht anlegbar, zeichne ohne Nachbearbeitung");
            return false;
        }
    }
    back_buffer_ = back;
    device_->set_render_target(scene_target());
    device_->set_viewport({0, 0, width_, height_});
    // 0x40a890 löscht das neue Ziel einmal; im Bild löscht SceneRTSelect 0x40abd0 Farbe und Tiefe.
    device_->clear(render::ClearPlanes::ColorDepth, clear_argb);
    return true;
}

void PostProcess::run_pass(render::RenderTarget* target, render::Texture* source, const FilterPass& pass,
                           FilterBlend blend) {
    FilterPass placed = pass;
    if (glow_) placed.quad = centred(pass.quad, target->width(), target->height());
    passes_.run(*target, {source, source, source, source}, placed, blend);
}

void PostProcess::draw_full_screen(render::RenderTarget* target, render::Texture* source, FilterBlend blend) {
    const render::StateSnapshot saved = device_->save_state();
    run_pass(target, source, {first_tap(), base_filter_quad()}, blend);
    device_->restore_state(saved);
    if (scene_.target) device_->set_render_target(scene_target());
}

void PostProcess::fade_trail(uint32_t fade) {
    device_->set_blend_color(render::argb_red(fade), render::argb_green(fade), render::argb_blue(fade),
                             render::argb_alpha(fade));
    draw_full_screen(streak_target(), scene_.color.get(), FilterBlend::Fade);  // the blend reads the target only
}

void PostProcess::draw_into_streaks(const std::function<void()>& draw_flares) {
    if (!scene_.target || !streak_step()) return;
    const render::StateSnapshot saved = device_->save_state();
    device_->set_render_target(streak_target());
    device_->set_viewport({0, 0, width_, height_});
    draw_flares();
    device_->restore_state(saved);
}

void PostProcess::add_light_streaks() {
    if (scene_.target) draw_full_screen(scene_target(), read_streaks(), FilterBlend::Add);
}

void PostProcess::apply_speed_blur(const SpeedBlurFrame& frame) {
    if (!scene_.target || !frame.active) return;
    const render::StateSnapshot saved = device_->save_state();

    FilterWeights quarter;
    quarter.fill(0.25f);  // Tabelle 0x7024b8 bzw. 0x3e800000 in 0x40cf90..0x40cfa8

    // 1. BlurDownsample4Tap 0x40d370: Szene -> A (halbe Größe).
    run_pass(blur_[0].target.get(), read_scene(), {quarter, downsample_quad(uint32_t(width_), uint32_t(height_))},
             FilterBlend::Opaque);
    // 2. BlurStreakPass4Tap 0x40d090: A -> B mit v * s.
    run_pass(blur_[1].target.get(), blur_[0].color.get(), {quarter, streak_quad(frame.pass1)}, FilterBlend::Opaque);
    // 3. Derselbe Durchgang mit 4 v: B -> A.
    run_pass(blur_[0].target.get(), blur_[1].color.get(), {quarter, streak_quad(frame.pass2)}, FilterBlend::Opaque);
    // 4. BlurComposite 0x40d6e0(1, A, Farbe 0xffffffff, Mischen an, 0xe, 0xf) ins Szenenziel:
    //    Ergebnis = A * w + Szene * (1 - w), w aus D3DRS_BLENDFACTOR (0x40d050).
    const float w = float(frame.blend) * kByteToWeight;
    device_->set_blend_color(w, w, w, w);
    run_pass(scene_target(), blur_[0].color.get(), {first_tap(), base_filter_quad()}, FilterBlend::Mix);
    count_blur_pass();

    device_->restore_state(saved);
}

void PostProcess::apply_post() {
    if (!scene_.target || !back_buffer_) return;
    render::StateSnapshot saved = device_->save_state();
    render::Texture* scene = read_scene();
    // RenderFrame 0x40a6b6: BlurComposite(1, {Szene}, 0xffffffff, Mischen aus, 2, 2) in den Bildpuffer.
    if (glow_)
        glow_->compose(*scene, *back_buffer_);
    else
        run_pass(back_buffer_, scene, {first_tap(), base_filter_quad()}, FilterBlend::Opaque);
    saved.target = back_buffer_;
    saved.viewport = {0, 0, back_buffer_->width(), back_buffer_->height()};
    device_->restore_state(saved);
    back_buffer_ = nullptr;
}
}  // namespace nfsu::fx
