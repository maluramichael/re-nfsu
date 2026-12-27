#pragma once
// -mode race: Rennen auf einer Strecke. Die Simulation (Kollision, Fahrphysik, Rennablauf, KI) steckt in
// engine/game/race_simulation; hier kommen Darstellung, Eingabe, Kamera, Effekte, Anzeige und Ton dazu:
//   Welt:      scene/city mit Streckendaten (Sektionswahl, Himmel, Spiegelung, Scheinwerfer, Lampen-Flares)
//   Autos:     scene/car_model mit car.efx, Pose (Karosserie, Räder) aus physics/vehicle, Cubemap gfx/car_environment
//   Kamera:    scene/chase_camera (CubicCameraMover), Eingabe game/player_input, Ton über GameAudio
//   Effekte:   fx/race_effects (Unschärfe, Partikel, Lichtschein der Autos)
//   Anzeige:   hud/hud (HUD_SingleRace.fng)
// Bildreihenfolge wie RenderFrame 0x40a580 / RenderFrameMain 0x409580, siehe draw().
#include <memory>
#include <string>
#include <vector>

#include "audio/engine_sound.h"
#include "audio/race_sounds.h"
#include "frontend/menu_input.h"
#include "frontend/pause_menu.h"
#include "fx/race_effects.h"
#include "game/player_input.h"
#include "game/race_simulation.h"
#include "gfx/car_environment.h"
#include "gfx/texture_cache.h"
#include "hud/hud.h"
#include "mode.h"
#include "netrace/net_race.h"
#include "post_race.h"
#include "scene/car_model.h"
#include "scene/chase_camera.h"
#include "scene/city.h"
#include "scene/rear_view.h"
#include "scene/traffic_models.h"
#include "wall_overlay.h"

namespace nfsu::app {

class RaceSession final : public Mode {
public:
    // request: Strecke, Richtung, Rennart und Auto schon aufgelöst (make_mode).
    RaceSession(Context& ctx, const ModeRequest& request);
    ~RaceSession() override;
    const char* name() const override { return "race"; }
    void update(float dt) override;
    void draw() override;
    void release_device_resources() override;
    bool captures_mouse() const override { return !paused_ && !post_; }
    bool draws_pointer() const override { return !captures_mouse() && pointer_.inside; }
    void observe(autopilot::Scene& scene) const override;
    Color clear_color() const override { return City::clear_color(); }

private:
    void log_events();
    // Race between games: joins this race to the connection, and one frame of it. Goes on in the pause menu and on the
    // pages after the race, the others do not wait. Returns the seconds the race moved.
    void start_net_race();
    float update_net_race(const VehicleControls& controls, float dt);
    float step_race(float dt);
    void update_status(float dt);
    void update_hud(float dt);
    // Parts of update_hud, race_display.cpp.
    void add_car_info(hud::HudState& s) const;
    void add_lap_info(hud::HudState& s) const;
    void add_race_info(hud::HudState& s);
    void add_drift_info(hud::HudState& s, const DriftScoring& d) const;
    void add_drag_info(hud::HudState& s, const DragRace& d) const;
    void add_map_info(hud::HudState& s) const;
    std::string net_name(int id, const std::string& car) const;
    hud::HudState::BoardRow board_row(int id, const std::string& car, bool human, int points) const;
    // The mirror never shows the player's own car (0x5710a4), the other passes not from inside it (inside_car).
    enum class CarPass { World, Reflection, Mirror };
    void draw_cars(GfxDevice* d3d, const CarScene& scene, CarPass pass) const;
    bool mirror_shown() const;
    void draw_mirror(GfxDevice* d3d, const CarScene& scene);
    void draw_traffic(GfxDevice* d3d, const CarScene& scene, bool reflected) const;
    void load_traffic(GfxDevice* d3d);
    void add_input_sources();  // Tastatur und Joystick mit der Belegung aus den Einstellungen
    void pause();
    void resume();
    void update_pause(float dt);
    void apply_options(const frontend::RaceOptionEffects& changed);
    void choose_camera(const GameOptions& options);  // and cut to it
    void press_scripted(float dt);                   // -keys
    ChaseTarget camera_target() const;
    void update_results(float dt);
    bool key_pressed(int vk);  // Flanke einer Taste (Window meldet nur gedrückt oder nicht)

    Context& ctx_;
    int track_id_ = 0;
    bool reverse_ = false;
    bool from_menu_ = false;
    std::string event_;
    ModeRequest request_;  // für Restart
    bool paused_ = false;
    frontend::MenuPointer pointer_;   // in the pause menu and on the pages after the race
    bool computer_drives_ = false;    // -autodrive or -autopilot
    frontend::MenuInput menu_input_;  // Tasten im Pausemenü
    float key_timer_ = 0.8f;          // -keys
    std::unique_ptr<PostRace> post_;  // Bildschirme nach dem Ziel
    bool keys_[256];  // Stand der Tasten im letzten Bild, anfangs alle gedrückt (Taste aus dem Menü loslassen)

    TextureCache textures_;
    std::unique_ptr<City> city_;
    std::unique_ptr<RaceSimulation> sim_;
    std::unique_ptr<netrace::NetRace> net_race_;     // only between games, after sim_
    std::vector<std::unique_ptr<CarModel>> models_;  // je Teilnehmer, gleiche Reihenfolge wie sim_
    std::unique_ptr<CarCatalog> catalog_;
    std::unique_ptr<TrafficModels> traffic_models_;  // nach catalog_ und textures_, nur mit Verkehr
    std::unique_ptr<CarEnvironment> environment_;    // D3DPOOL_DEFAULT, wird nach einem Reset neu angelegt
#if !NFSU_D3D9
    uint32_t environment_frame_ = 0;  // native: update the car cubemap every other frame
#endif
    RearViewMirror mirror_;  // D3DPOOL_DEFAULT
    std::unique_ptr<ChaseCamera> chase_;
    std::unique_ptr<fx::RaceEffects> fx_;
    std::unique_ptr<hud::Hud> hud_;
    std::unique_ptr<frontend::PauseMenu> pause_;  // ab der ersten Pause, nach hud_ (nutzt dessen Sprachtexte)
    std::unique_ptr<WallOverlay> walls_;
    PlayerInput input_;
    VehicleControls controls_;
    audio::RaceSoundInput sound_;  // sammelt die Ereignisse eines Bilds
    audio::EngineFrame engines_;
    std::vector<bool> large_traffic_;  // per kind of traffic, for its horn
    std::vector<fx::EffectsCar> fx_cars_;

    // Uhr der Anzeige in Sekunden (0x73ad34 * 0.00025). Beginnt über 0, weil 0 dort "nicht gesetzt" heißt.
    double clock_ = 1.0;
    double countdown_begin_ = 0;
    double race_begin_ = 0;

    float finished_for_ = 0;
    float log_timer_ = 0;
    int frames_ = 0;
    float frame_seconds_ = 0;
    bool back_held_ = true;  // Rücktaste erst nach dem Loslassen werten (kam evtl. aus dem Menü)
};

}  // namespace nfsu::app
