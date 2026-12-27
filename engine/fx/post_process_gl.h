#pragma once
// Nachbearbeitung wie im PC-Spiel bei MOTIONBLUR ([0x700e98], Grafikstufe 3, GraphicsQuality_Set 0x410ed0):
// die Szene geht in ein Render-Target in Fenstergröße (SceneRTCreate 0x40a890, Format [0x702a80] = 21
// A8R8G8B8), nach der Welt läuft die Geschwindigkeitsunschärfe über zwei Ziele halber Größe (BlurCreateRTs
// 0x40cb80, [0x702a28] = 21 A8R8G8B8), danach kommen Autos, Partikel und Lichtschein, am Ende kopiert
// RenderFrame 0x40a580 das Szenenziel in den Bildpuffer (BlurComposite 0x40d6e0 ohne Mischen).
// Alle Durchgänge über fx/filter.efx (hier shaders/filter.*), CullMode NONE, Z aus.
//
// Verwendung (Reihenfolge wie RenderFrameMain 0x409580):
//   post.begin_scene_target(clear);      // statt in den Bildpuffer
//   ... Welt zeichnen ...
//   post.apply_speed_blur(frame);        // 0x40cd40, nur Welt wird unscharf
//   ... Autos, Partikel, Lichtschein ...
//   post.apply_post();                   // 0x40a580: Szene -> Bildpuffer
// Geht ein Render-Target nicht anzulegen, zeichnet alles wie bisher direkt in den Bildpuffer (enabled() false).
// Vor IDirect3DDevice9::Reset (Größenänderung, verlorenes Gerät) release() aufrufen: die Ziele liegen in
// D3DPOOL_DEFAULT; begin_scene_target legt sie danach neu an.
#include <cstdint>
#include <functional>
#include <memory>

#include "fx/filter_quad.h"
#include "fx/post_process_common.h"
#include "fx/speed_blur.h"
#include "gfx/gfx_device.h"
#include "render/device.h"

namespace nfsu::fx {

class PostProcessGl : public PostProcessCommon {
public:
    explicit PostProcessGl(GfxDevice* device);
    ~PostProcessGl() override;
    PostProcessGl(const PostProcessGl&) = delete;
    PostProcessGl& operator=(const PostProcessGl&) = delete;
    PostProcessGl(PostProcessGl&&) = delete;
    PostProcessGl& operator=(PostProcessGl&&) = delete;

    // Setzt das Szenenziel (mit der Tiefe des Geräts) und löscht es. Legt die Ziele bei Bedarf an
    // (Größe = aktueller Bildpuffer). false: kein Szenenziel, es wird direkt in den Bildpuffer gezeichnet.
    bool begin_scene_target(uint32_t clear_argb);

    // SpeedBlurPass 0x40cd40 ab "t >= 1/255": Verkleinern, zwei Streifendurchgänge, Überblenden mit
    // BLENDFACTOR ins Szenenziel. Ohne Szenenziel oder bei frame.active == false nichts.
    void apply_speed_blur(const SpeedBlurFrame& frame);

    // Light streaks, see PostProcessCommon.
    void draw_into_streaks(const std::function<void()>& draw_flares);
    void add_light_streaks();

    // 0x40a580: Szenenziel 1:1 (Gewicht 1, ohne Mischen) in den Bildpuffer, danach wieder dorthin zeichnen.
    void apply_post();

    // Gibt die Ziele frei (vor Reset). Shader und Zustand bleiben.
    void release();

    bool enabled() const { return static_cast<bool>(scene_); }

private:
    bool create_targets(int width, int height);
    void run_pass(render::RenderTarget* target, render::Texture* const textures[4], const float weights[4][4],
                  const FilterQuad& quad, bool blend);
    void run_pass_pipeline(render::RenderTarget* target, render::Texture* const textures[4], const float weights[4][4],
                           const FilterQuad& quad, render::Pipeline* pipeline);
    void draw_full_screen(render::RenderTarget* target, render::Texture* source, render::Pipeline* pipeline);

    render::Device* device_;
    std::unique_ptr<render::Program> filter_;
    std::unique_ptr<render::Pipeline> filter_opaque_;
    std::unique_ptr<render::Pipeline> filter_blend_;
    std::unique_ptr<render::Pipeline> filter_fade_;
    std::unique_ptr<render::Pipeline> filter_add_;
    std::unique_ptr<render::Buffer> params_;
    render::VertexLayout layout_;
    render::SamplerDesc sampler_;
    std::unique_ptr<render::Texture> scene_;
    std::unique_ptr<render::Texture> scene_depth_;
    std::unique_ptr<render::RenderTarget> scene_surface_;
    std::unique_ptr<render::Texture> blur_[2];
    std::unique_ptr<render::RenderTarget> blur_surface_[2];
    std::unique_ptr<render::Texture> streak_;
    std::unique_ptr<render::RenderTarget> streak_surface_;
    render::RenderTarget* back_buffer_ = nullptr;  // gemerkt in begin_scene_target
    int width_ = 0, height_ = 0;
    void fade_trail(uint32_t fade) override;
    bool has_scene_target() const override { return enabled(); }

    bool failed_ = false;  // creating the targets failed once: not again every frame
};

}  // namespace nfsu::fx
