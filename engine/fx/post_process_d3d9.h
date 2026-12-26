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

#include <d3d9.h>

#include "fx/filter_quad.h"
#include "fx/speed_blur.h"
#include "gfx/com_ptr.h"
#include "gfx/gfx_device.h"

namespace nfsu {
class ShaderProgram;
}  // namespace nfsu

namespace nfsu::fx {

class PostProcessD3D9 {
public:
    explicit PostProcessD3D9(GfxDevice* device);
    ~PostProcessD3D9();
    PostProcessD3D9(const PostProcessD3D9&) = delete;
    PostProcessD3D9& operator=(const PostProcessD3D9&) = delete;

    // Setzt das Szenenziel (mit der Tiefe des Geräts) und löscht es. Legt die Ziele bei Bedarf an
    // (Größe = aktueller Bildpuffer). false: kein Szenenziel, es wird direkt in den Bildpuffer gezeichnet.
    bool begin_scene_target(uint32_t clear_argb);

    // SpeedBlurPass 0x40cd40 ab "t >= 1/255": Verkleinern, zwei Streifendurchgänge, Überblenden mit
    // BLENDFACTOR ins Szenenziel. Ohne Szenenziel oder bei frame.active == false nichts.
    void apply_speed_blur(const SpeedBlurFrame& frame);

    // Light streaks 0x409b70: a second target of window size keeps the flares and fades by 0x8296b4 per step (red
    // 0.51, green 0.59, blue 0.71). At most 60 steps a second, so the trail does not depend on the frame rate.
    // Per frame: fade after begin_scene_target, draw every flare of the frame through draw_into_streaks (depth of
    // the scene; skipped on frames without a step), then add_light_streaks adds the target onto the scene.
    void fade_light_streaks(float dt);
    void draw_into_streaks(const std::function<void()>& draw_flares);
    void add_light_streaks();
    // The frame drawn so far is thrown away: the next fade empties the trail and draws into it again.
    void reset_light_streaks() { streak_reset_ = true; }

    // 0x40a580: Szenenziel 1:1 (Gewicht 1, ohne Mischen) in den Bildpuffer, danach wieder dorthin zeichnen.
    void apply_post();

    // Gibt die Ziele frei (vor Reset). Shader und Zustand bleiben.
    void release();

    bool enabled() const { return static_cast<bool>(scene_); }
    // Für Tests und das Protokoll.
    int blur_passes() const { return blur_passes_; }

private:
    bool create_targets(UINT width, UINT height);
    void draw_full_screen(IDirect3DSurface9* target, IDirect3DTexture9* source, DWORD src_blend, DWORD dest_blend);
    // Ein Filterdurchgang: Ziel setzen, Texturen/Gewichte, Viereck zeichnen (Muster von 0x40d090/0x40d370/0x40d6e0).
    void run_pass(IDirect3DSurface9* target, IDirect3DTexture9* const textures[4], const float weights[4][4],
                  const FilterQuad& quad, bool blend, DWORD src_blend, DWORD dest_blend);

    IDirect3DDevice9* device_;
    std::unique_ptr<ShaderProgram> filter_;
    ComPtr<IDirect3DTexture9> scene_;            // [0x736460]
    ComPtr<IDirect3DSurface9> scene_surface_;    // [0x736464]
    ComPtr<IDirect3DTexture9> blur_[2];          // [0x71ab9c], [0x71aba0]
    ComPtr<IDirect3DSurface9> blur_surface_[2];  // [0x71aba8], [0x71abac]
    ComPtr<IDirect3DSurface9> back_buffer_;      // gemerkt in begin_scene_target
    ComPtr<IDirect3DTexture9> streak_;           // [0x71aba4]
    ComPtr<IDirect3DSurface9> streak_surface_;   // [0x71abb0]
    float streak_due_ = 0;                       // seconds not yet faded
    bool streak_step_ = false;                   // this frame draws into the trail
    bool streak_reset_ = false;
    UINT width_ = 0, height_ = 0;
    bool failed_ = false;  // Anlegen ging schon einmal schief: nicht jedes Bild neu versuchen
    int blur_passes_ = 0;
};

}  // namespace nfsu::fx
