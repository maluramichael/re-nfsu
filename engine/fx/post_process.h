#pragma once
// Nachbearbeitung wie im PC-Spiel bei MOTIONBLUR ([0x700e98], Grafikstufe 3, GraphicsQuality_Set 0x410ed0):
// die Szene geht in ein Render-Target in Fenstergröße (SceneRTCreate 0x40a890, Format [0x702a80] = 21
// A8R8G8B8), nach der Welt läuft die Geschwindigkeitsunschärfe über zwei Ziele halber Größe (BlurCreateRTs
// 0x40cb80, [0x702a28] = 21 A8R8G8B8), danach kommen Autos, Partikel und Lichtschein, am Ende kopiert
// RenderFrame 0x40a580 das Szenenziel in den Bildpuffer (BlurComposite 0x40d6e0 ohne Mischen).
// Alle Durchgänge über fx/filter.efx (hier shaders/filter.*), CullMode NONE, Z aus.
//
// Verwendung (Reihenfolge wie RenderFrameMain 0x409580):
//   post.begin_scene_target(clear, area); // statt in den Bildpuffer
//   ... Welt zeichnen ...
//   post.apply_speed_blur(frame);        // 0x40cd40, nur Welt wird unscharf
//   ... Autos, Partikel, Lichtschein ...
//   post.apply_post();                   // 0x40a580: Szene -> Bildpuffer
// Geht ein Render-Target nicht anzulegen, zeichnet alles wie bisher direkt in den Bildpuffer (enabled() false).
// area is the part of the back buffer the scene belongs to: all of it, or the half of one player in split screen. The
// targets have its size, begin_scene_target makes them anew when it changes. Two views need a PostProcess each.
#include <cstdint>
#include <functional>
#include <memory>

#include "fx/filter_passes.h"
#include "fx/filter_quad.h"
#include "fx/glow.h"
#include "fx/post_process_common.h"
#include "fx/speed_blur.h"
#include "gfx/gfx_device.h"
#include "gfx/multisample.h"
#include "render/device.h"

namespace nfsu::fx {

class PostProcess : public PostProcessCommon {
public:
    explicit PostProcess(GfxDevice* device);
    ~PostProcess() override;
    PostProcess(const PostProcess&) = delete;
    PostProcess& operator=(const PostProcess&) = delete;
    PostProcess(PostProcess&&) = delete;
    PostProcess& operator=(PostProcess&&) = delete;

    // Setzt das Szenenziel (mit der Tiefe des Geräts) und löscht es. Legt die Ziele bei Bedarf an
    // (Größe = area). false: kein Szenenziel, es wird direkt in den Bildpuffer gezeichnet.
    bool begin_scene_target(uint32_t clear_argb, const render::Viewport& area);

    // SpeedBlurPass 0x40cd40 ab "t >= 1/255": Verkleinern, zwei Streifendurchgänge, Überblenden mit
    // BLENDFACTOR ins Szenenziel. Ohne Szenenziel oder bei frame.active == false nichts.
    void apply_speed_blur(const SpeedBlurFrame& frame);

    // Light streaks, see PostProcessCommon.
    void draw_into_streaks(const std::function<void()>& draw_flares);
    void add_light_streaks();

    // 0x40a580: Szenenziel 1:1 (Gewicht 1, ohne Mischen) in seinen Teil des Bildpuffers, danach wieder dorthin
    // zeichnen.
    void apply_post();

    bool enabled() const { return static_cast<bool>(scene_.target); }

private:
    bool create_targets(int width, int height);
    void create_multisampled(const gfx::SceneFormat& format);
    // Where the scene and the flares of the trail are drawn. With several samples per pixel these are targets of
    // their own, and read_scene and read_streaks give the averaged pictures.
    render::RenderTarget* scene_target() const {
        return scene_ms_.target ? scene_ms_.target.get() : scene_.target.get();
    }
    render::RenderTarget* streak_target() const {
        return streak_ms_.target ? streak_ms_.target.get() : streak_.target.get();
    }
    render::Texture* read_scene();
    render::Texture* read_streaks();
    void release_targets();
    // All four taps read the same picture.
    void run_pass(render::RenderTarget* target, render::Texture* source, const FilterPass& pass, FilterBlend blend);
    void draw_full_screen(render::RenderTarget* target, render::Texture* source, FilterBlend blend);

    render::Device* device_;
    FilterPasses passes_;
    std::unique_ptr<Glow> glow_;  // enhanced look only
    std::unique_ptr<render::Texture> scene_depth_;
    gfx::ColorTarget scene_;
    gfx::ColorTarget blur_[2];
    gfx::ColorTarget streak_;
    std::unique_ptr<render::Texture> depth_ms_;  // enhanced look only
    gfx::ColorTarget scene_ms_;
    gfx::ColorTarget streak_ms_;
    render::RenderTarget* back_buffer_ = nullptr;  // gemerkt in begin_scene_target
    render::Viewport area_;                        // of the back buffer, likewise
    int width_ = 0, height_ = 0;                   // of the targets
    void fade_trail(uint32_t fade) override;
    bool has_scene_target() const override { return enabled(); }

    bool failed_ = false;  // creating the targets failed once: not again every frame
};

}  // namespace nfsu::fx
