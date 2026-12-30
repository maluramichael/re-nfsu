#pragma once
// -mode race: Rennen auf einer Strecke. Die Simulation (Kollision, Fahrphysik, Rennablauf, KI) steckt in
// engine/game/race_simulation; hier kommen Darstellung, Eingabe, Kamera, Effekte, Anzeige und Ton dazu:
//   Welt:      scene/city mit Streckendaten (Sektionswahl, Himmel, Spiegelung, Scheinwerfer, Lampen-Flares)
//   Autos:     scene/car_model mit car.efx, Pose (Karosserie, Räder) aus physics/vehicle, Cubemap gfx/car_environment
//   Kamera:    scene/chase_camera (CubicCameraMover), Eingabe game/player_input, Ton über GameAudio
//   Effekte:   fx/race_effects (Unschärfe, Partikel, Lichtschein der Autos)
//   Anzeige:   hud/hud (HUD_SingleRace.fng)
// Split screen (ModeRequest::second): two humans, each with a camera, effects, HUD and input of their own, player 1 in
// the upper half and player 2 in the lower one (2PHudTop.fng and 2PHudBot.fng, Player constructor 0x42b370).
// Bildreihenfolge wie RenderFrame 0x40a580 / RenderFrameMain 0x409580, siehe draw().
#include <array>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/engine_sound.h"
#include "audio/race_sounds.h"
#include "audio/start_revs.h"
#include "frontend/menu_input.h"
#include "frontend/pause_menu.h"
#include "fx/race_effects.h"
#include "game/force_feedback.h"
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
#include "scene/crowd.h"
#include "scene/rear_view.h"
#include "scene/scene_playback.h"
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
    bool captures_mouse() const override { return !paused_ && !post_; }
    bool draws_pointer() const override { return !captures_mouse() && pointer_.inside; }
    void observe(autopilot::Scene& scene) const override;
    bool request_close() override;
    Color clear_color() const override { return City::clear_color(); }

private:
    // What one human has of their own.
    struct View {
        std::unique_ptr<ChaseCamera> chase;
        std::unique_ptr<fx::RaceEffects> fx;
        std::unique_ptr<hud::Hud> hud;
        std::unique_ptr<CarEnvironment> environment;
        PlayerInput input;
        ForceFeedback feedback;
        VehicleControls controls;
    };
    bool split() const { return players_ > 1; }

    // Parts of the constructor.
    RaceSetup race_setup(const ModeRequest& request, const CareerRun* run, bool repeatable) const;
    CarOptions racer_look(size_t k, const ModeRequest& request, const CareerRun* run) const;
    std::vector<std::vector<uint32_t>> load_car_models(const ModeRequest& request, const CareerRun* run);
    void load_effects(const std::vector<std::vector<uint32_t>>& car_solids);
    void setup_views(const GameOptions& chosen);
    void start_race_sounds(const RaceSetup& setup, const ModeRequest& request);

    void log_events();
    // Race between games: joins this race to the connection, and one frame of it. Goes on in the pause menu and on the
    // pages after the race, the others do not wait. Returns the seconds the race moved.
    void start_net_race();
    float update_net_race(const VehicleControls& controls, float dt);
    float step_race(float dt);
    static fx::BrokenLamps broken_lamps(const DamageStages& damage);
    void update_damage();            // of the cars in a drag race, race_damage.cpp
    void update_feedback(float dt);  // wheel and pad of each player, race_feedback.cpp
    void update_status(float dt);
    void update_stopped(float dt);
    void update_world(float game_dt);
    void update_hud(float dt);
    // Parts of update_hud, race_display.cpp.
    void update_hud(size_t player, float dt);
    void add_car_info(hud::HudState& s, size_t player) const;
    void add_lap_info(hud::HudState& s, size_t player) const;
    void add_race_info(hud::HudState& s, size_t player);
    void add_drift_info(hud::HudState& s, const DriftScoring& d, size_t player) const;
    void add_drag_info(hud::HudState& s, const DragRace& d, size_t player) const;
    void add_map_info(hud::HudState& s, size_t player) const;
    std::string net_name(int id, const std::string& car) const;
    hud::HudState::BoardRow board_row(int id, const std::string& car, bool human, int points) const;
    // The mirror never shows the player's own car (0x5710a4), the other passes not from inside it (inside_car).
    enum class CarPass { World, Reflection, Mirror };
    void draw_cars(GfxDevice* d3d, const CarScene& scene, CarPass pass, size_t player) const;
    // The world as one player sees it, into the given part of the picture.
    void draw_view(size_t player, const ScreenRect& region);
    CityView city_view_of(size_t player, const ScreenRect& region) const;  // the camera of one player
    void draw_environment(View& own, const CityView& view, CarScene& scene);
    bool drop_hidden_camera(View& own, const CityView& view, const Mat4& car) const;  // true: draw it again
    bool mirror_shown() const;
    void draw_mirror(GfxDevice* d3d, const CarScene& scene);
    std::vector<TrafficInstance> visible_traffic(const CarScene& scene) const;
    void cast_cars(GfxDevice* d3d, const CarScene& scene, const CastPlacer& place, size_t player) const;
    void draw_traffic(GfxDevice* d3d, const CarScene& scene, bool reflected) const;
    void load_traffic(GfxDevice* d3d);
    void sync_car_lod();  // rebuild cars and traffic when Car Geometry Detail changed while paused
    // The people at the start and the finish line, race_crowd.cpp. Those at the start are loaded before the
    // simulation: their scene says how long the countdown is.
    std::optional<Crowd::Parts> load_start_people(const RaceSetup& setup) const;
    void place_start_crowd(Crowd::Parts people, const RaceSetup& setup, bool with_scene);
    void update_crowd();
    std::optional<TrackMarker> line_on_ground(const char* name) const;
    std::string ingameb_path() const;
    Crowd::Parts read_scene(const TrackInfo& track, const ChunkFile& ingameb, int scene) const;
    // The scene before the countdown, race_start_scene.cpp. While it runs the simulation stands still and stand-ins
    // of the cars drive, so the race after it is the same with and without the scene.
    void begin_start_scene(const Crowd::Parts& parts, const Mat4& place, const std::vector<int>& positions);
    void update_start_scene(float dt);
    void play_scene(float dt);
    void add_scene_cars(const std::vector<size_t>& places);  // per racer: 0 = first car of the scene
    void place_scene_cars();
    void end_start_scene();
    // The scene at the finish line behind the pages after the race, race_end_scene.cpp.
    void begin_end_scene();
    void play_end_sounds(float dt);
    std::vector<size_t> end_scene_places() const;
    bool car_shown(size_t racer) const;
    const Vehicle& shown_vehicle(size_t racer) const;
    CarPose shown_pose(size_t racer) const;
    bool hides_camera(size_t racer) const;  // the camera of the scene is inside this car
    bool drives_from_inside(size_t player) const { return !scene_ && views_[player].chase->inside_car(); }
    bool split_picture() const { return split() && !scene_; }
    void collect_fx_cars();
    void play_sounds(const std::vector<BodyContact>& contacts, float dt);
    void rev_engines(float dt);  // of the computer's cars until GO, race_start_scene.cpp
    void add_input_sources();    // Tastatur und Joystick mit der Belegung aus den Einstellungen
    void pause();
    void resume();
    void update_pause(float dt);
    void apply_options(const frontend::RaceOptionEffects& changed);
    void apply_view_options(size_t player, const frontend::RaceOptionEffects& changed);
    void choose_camera(size_t player, const GameOptions& options);  // and cut to it
    ChaseTarget camera_target(size_t player) const;
    void press_scripted(float dt);  // -keys
    void update_results(float dt);
    bool key_pressed(int vk);  // Flanke einer Taste (Window meldet nur gedrückt oder nicht)

    Context& ctx_;
    int track_id_ = 0;
    bool reverse_ = false;
    uint32_t seed_ = 0;  // of the race, chooses the scenes before and after it too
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
    std::unique_ptr<Crowd> crowd_;            // null: nobody at the start or finish line
    std::vector<MovingModel> moving_models_;  // of this picture
    std::unique_ptr<RaceSimulation> sim_;
    struct SceneCar {
        std::unique_ptr<Vehicle> vehicle;
        const ScenePlayback::Car* moved = nullptr;  // null: stays on its place
    };
    std::unique_ptr<ScenePlayback> scene_;           // until the countdown and, with post_, after the race
    std::vector<SceneCar> scene_cars_;               // per racer while scene_ runs, else empty
    std::vector<audio::StartRevs> start_revs_;       // until GO, for the racers after the players
    std::unique_ptr<netrace::NetRace> net_race_;     // only between games, after sim_
    std::vector<std::unique_ptr<CarModel>> models_;  // je Teilnehmer, gleiche Reihenfolge wie sim_
    std::vector<CarOptions> racer_options_;          // build inputs of models_, for a live Car Geometry Detail change
    int car_lod_ = -1;                               // LOD currently built into models_ and traffic_models_
    std::vector<CarDamage> damage_;                  // the same order, only in a drag race
    std::unique_ptr<CarCatalog> catalog_;
    std::unique_ptr<TrafficModels> traffic_models_;  // nach catalog_ und textures_, nur mit Verkehr
    RearViewMirror mirror_;                          // one player only
    std::array<View, RaceSimulation::kMaxHumans> views_;
    size_t players_ = 1;
    std::unique_ptr<frontend::PauseMenu> pause_;  // ab der ersten Pause, nach views_ (nutzt Sprachtexte der Anzeige)
    std::unique_ptr<WallOverlay> walls_;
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
