#pragma once
// Alle Effekte eines Rennens hinter einer Schnittstelle für app/race_mode (siehe docs/module-effects.md). Reihenfolge
// eines Bildes wie RenderFrameMain 0x409580 (Spieleransicht):
//
//   fx.update(dt, cars, eye, view);          // Weltschritte: Partikel bewegen (0x403a60), Autoeffekte (0x4286a0)
//   fx.begin_scene(clear, area);             // Szene ins Render-Target (0x40a890 / SceneRTSelect 0x40abd0)
//   ... road reflection (City), in it fx.draw_reflected_flares(...) ...
//   ... Welt (City) ...
//   fx.after_world(horizon);                 // Geschwindigkeitsunschärfe 0x40cd40
//   ... Autos ...
//   fx.draw_overlays(view, projection, w);   // Partikel 0x404110, dann Lichtschein 0x56d8d0/0x5447c0
//   fx.end_scene();                          // Szene -> Bildpuffer (0x40a580)
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "core/math.h"
#include "fx/car_effects.h"
#include "fx/lamp_flares.h"
#include "fx/particle_defs.h"
#include "fx/particle_system.h"
#include "fx/post_process.h"
#include "fx/speed_blur.h"
#include "fx/world_emitters.h"
#include "gfx/gfx_device.h"

namespace nfsu {
class TrackCollision;
class Vehicle;
}  // namespace nfsu

namespace nfsu::fx {

class EffectsRenderer;

// Schalter (alle an = Grafikstufe 3 des Originals, GraphicsQuality_Set 0x410ed0).
struct EffectsOptions {
    bool motion_blur = true;    // [0x700e98] MOTIONBLUR, nur Stufe 3
    bool particles = true;      // [0x700ea8], ab Stufe 1
    bool flares = true;         // [0x700ea0], immer 1
    bool light_streaks = true;  // [0x700e9c] LIGHTSTREAKS, nur Stufe 3 (0x409b70)
    bool split_screen = false;  // [0x736498] == 3
    bool low_detail = false;    // [0x700eb0] < 2: jeder zweite Partikel fällt weg (Stufen 0 und 1)
    // Prüfschalter, nicht Original im Rennen: Marke "Sonderkamera aktiv" ([0x73654c]) dauerhaft setzen, damit
    // die Unschärfe auch im Stand mit t = 0.65 läuft (wie im Spiel bei Sprungkamera und Zonenvorschau).
    bool force_special_camera = false;
};

// Ein Auto, wie es die Effekte je Bild brauchen.
struct EffectsCar {
    const Vehicle* vehicle = nullptr;
    float brake = 0;       // Bremseingabe 0..1 (Rücklicht-Schein)
    bool nitro = false;    // Nitro aktiv (fehlt in physics/vehicle, deshalb von außen)
    bool human = false;    // Spielerauto (Fehlzündung nur dort)
    bool traffic = false;  // Verkehrsauto (Typ 3): andere Lichtstärken (0x56d8d0)
    BrokenLamps broken;    // these do not glow
};

// Light and exhaust markers of a car from <car_dir>/<car>/GEOMETRY.BIN, only of the solids in solid_hashes (the parts
// of the assembled car; empty = all). Empty without the file.
struct CarMarkers {
    std::vector<CarLightMarker> lights;
    std::vector<Mat4> exhausts;
};
CarMarkers load_car_markers(const std::string& car_dir, const std::string& car,
                            const std::vector<uint32_t>& solid_hashes);

// Whose eyes a picture shows.
struct Onlooker {
    std::optional<size_t> inside;  // index of the car the camera is in (camera+0x280)
    bool mirror = false;           // the rear view mirror
};

class RaceEffects {
public:
    RaceEffects(GfxDevice* device, const std::string& data_dir, EffectsOptions options = {});
    ~RaceEffects();

    // Takes over changed switches from the options screen (graphics level/preset, Screen_PC_Customize_Graphics
    // 0x416a40).
    void set_options(EffectsOptions options);

    // Lichter und Auspuffmarker eines Autos (Index wie in update) aus Cars/<car>/GEOMETRY.BIN, nur Marker der
    // Solids in solid_hashes (die Teile des zusammengebauten Autos; leer = alle). Fehlende Datei: keine Lichter.
    void add_car(size_t index, const std::string& car, const std::vector<uint32_t>& solid_hashes);

    // Straßenlampen der Strecke aus Tracks/TRACKB<id>.lzc (Chunk 0x135102). Ohne Datei: keine Lampen.
    void set_track(int track_id);
    size_t lamp_count() const { return lamps_.size(); }

    // Smoke, steam and the other emitters standing in the city (world_emitters.h). Without the file: none.
    void load_world_emitters(int track_id);
    size_t world_emitter_count() const { return world_ ? world_->emitters().size() : 0; }

    // Ein Bild. Intern feste Weltschritte von 1/60 s wie RaceSimulation::kStep (vermutet: der Weltschritt
    // 0x420b40 des Spiels läuft ebenso fest).
    void update(float dt, const std::vector<EffectsCar>& cars, Vec3 eye, const Mat4& view);
    void camera_cut() { blur_.cut(); }
    // Die Ansicht aus update() wurde vor der Anzeige verworfen: Unschärfe für die Ersatzansicht neu rechnen.
    void replace_view(Vec3 eye, const Mat4& view);

    // Sparks of one contact (0x465830), only within 50 m of the camera. Call after update().
    void contact(const BodyContact& c);
    // Glass of a part that breaks at a place of this car (car space), group: CARFX_BREAK_*. Call after update().
    void break_glass(const std::string& group, const Vehicle& car, Vec3 place, float strength);

    // area: the part of the back buffer this view fills.
    bool begin_scene(uint32_t clear_argb, const render::Viewport& area);
    // horizon: how far the projection moves it up, as a share of half the height (m[2][1]).
    void after_world(float horizon);
    // Draws flares (street lamps of the city, car lights): with light streaks into the trail target, else directly.
    void flare_layer(const std::function<void()>& draw_flares);
    void draw_overlays(const Mat4& view, const Mat4& projection, float viewport_width, const Onlooker& onlooker = {});
    // The car lights in the road reflection (0x570d00 with mode 2). The original draws no particles there and neither
    // of the two in the cube map of the car paint. hidden: index of the car the camera is in.
    void draw_reflected_flares(const Mat4& view, const Mat4& projection, float viewport_width,
                               const TrackCollision& ground, std::optional<size_t> hidden);
    void end_scene();

    const SpeedBlurFrame& blur_frame() const { return frame_; }
    const ParticleSystem& particles() const { return system_; }
    const std::vector<ParticleEmitterDef>& defs() const { return defs_; }
    size_t flare_quads() const { return flare_quads_; }

private:
    CarFxInput car_input(size_t index, const EffectsCar& car, Vec3 eye) const;
    bool streaks_on() const { return scene_active_ && options_.light_streaks; }
    bool shows_lights(size_t index, const FlareView& view, std::optional<size_t> inside) const;
    void draw_flares(const FlareView& view, const Mat4& view_proj, std::optional<size_t> inside);
    void log_status(float dt);  // jede Sekunde eine Zeile ins Log (Tempo, Unschärfe, Partikel, Schlupf, Schein)

    GfxDevice* device_;
    EffectsOptions options_;
    std::string car_dir_;
    std::vector<ParticleEmitterDef> defs_;
    ParticleSystem system_;
    std::unique_ptr<WorldEmitters> world_;
    std::unique_ptr<CarEffects> car_fx_;
    std::unique_ptr<EffectsRenderer> renderer_;
    PostProcess post_;
    SpeedBlur blur_;
    SpeedBlur blur_before_;  // Stand vor dem letzten update
    float view_dt_ = 0;
    Vec3 eye_;
    SpeedBlurFrame frame_;
    std::vector<CarMarkers> markers_;
    std::vector<FlareLight> lamps_;
    std::string data_dir_;
    std::vector<EffectsCar> cars_;  // Stand des letzten update (für die Lichter)
    std::vector<CarFxInput> car_inputs_;
    std::vector<std::optional<float>> landed_;  // bottom_out_total of each car that the effects have seen
    std::vector<ParticleBatch> particle_batches_;
    std::vector<FlareQuad> flare_quads_scratch_;
    float step_accumulator_ = 0;
    float log_timer_ = 0;
    bool scene_active_ = false;
    size_t flare_quads_ = 0;
};

}  // namespace nfsu::fx
