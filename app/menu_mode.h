#pragma once
// -mode menu: Hauptmenü aus den FEng-Paketen (engine/frontend). QUICK RACE, Modus und Strecke wählen,
// Enter auf der Strecke führt in die Autowahl (Auto in 3D mit Frontend-Licht, C = Tuning), Enter dort startet
// das Rennen (ModeRequest "race").
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "frontend/front_end.h"
#include "frontend/menu_wheel.h"
#include "fx/enhanced_picture.h"
#include "fx/lamp_flares.h"
#include "gfx/border_fill.h"
#include "gfx/car_environment.h"
#include "gfx/texture_cache.h"
#include "mode.h"
#include "online_play.h"
#include "scene/car_model.h"
#include "scene/fe_scene.h"

namespace nfsu::app {

class MenuMode final : public Mode {
public:
    // request.career_return: gleich in den Underground-Knotenpunkt (nach einem Karriererennen).
    MenuMode(Context& ctx, const ModeRequest& request);
    ~MenuMode() override;
    MenuMode(const MenuMode&) = delete;
    MenuMode& operator=(const MenuMode&) = delete;
    MenuMode(MenuMode&&) = delete;
    MenuMode& operator=(MenuMode&&) = delete;
    const char* name() const override { return "menu"; }
    void update(float dt) override;
    void draw() override;
    bool draws_pointer() const override { return menu_.pointer().inside; }
    bool request_close() override;
    void observe(autopilot::Scene& scene) const override;

private:
    void press_scripted(float dt);
    void update_wheel();
    void update_car(float dt);
    void load_car(const std::string& wanted, const CarOptions& options);
    FeCameraParams camera_goal() const;
    void update_camera(float dt);
    void look_around(const FeCameraParams& goal, float dt);
    void update_idle_orbit(float dt, bool selecting);
    void take_over_idle_orbit();
    // Werkstatt und Auto hinter der Oberfläche; cover: Titelseite eines Magazins (Kamera aus der Pose, ohne Werkstatt).
    void draw_stage(const ScreenRect& ui, const CoverPose* cover, bool wide);
    // Environment map of the car and mirror image of the wet road; sets scene.environment.
    void draw_tunnel_passes(CarScene& scene, const FeView& view, const CarPose& pose);
    void draw_car_flares(const FeView& view, const CarPose& pose);
    bool start_movie();
    void speak();
    void update_options();
    void start_career_race(const frontend::CareerStart& start);

    Context& ctx_;
    frontend::FrontEnd menu_;
    OnlinePlay online_;
    frontend::MenuWheel wheel_;
    float key_timer_ = 1.5f;
    // Auto der Autowahl und Garage, erst beim ersten Bedarf geladen.
    std::unique_ptr<TextureCache> car_textures_;
    std::unique_ptr<CarCatalog> catalog_;
    std::unique_ptr<CarModel> car_;
    std::string car_name_;
    size_t car_choice_ = 0;  // FrontEndFlow::car_choice of the loaded car
    CarPartChoices car_parts_;
    int car_brake_level_ = 0;
    int car_engine_level_ = 0;
    int car_lod_ = 0;
    std::vector<fx::CarLightMarker> car_lights_;
    FeCarSwap swap_;                               // drive off / drive in on a car change
    bool lower_ = true;                            // the camera lowers before the old car leaves
    std::unique_ptr<CarEnvironment> environment_;  // environment map of the car, default pool
    // Hintergrundszene: Auto fährt durch den Tunnel (scene/fe_scene.h); nullptr, wenn die Daten fehlen.
    std::unique_ptr<FrontEndScene> scene_;
    FeCameraParams cam_from_, cam_to_ = FeCameraParams::preset0();
    float cam_t_ = 1, cam_duration_ = 1;
    FeIdleOrbit idle_orbit_;  // Leerlauf der Autowahl und Garage: Kamera dreht nach 30 s um das Auto
    unsigned seen_presses_ = 0;
    // Set while the player looks around with the mouse: the view the screen asked for when it began.
    std::optional<FeCameraParams> free_look_from_;
    double last_draw_s_ = 0;
    fx::EnhancedPicture enhanced_;
    BorderFill border_;  // Ränder um das 4:3-Menü
};

}  // namespace nfsu::app
