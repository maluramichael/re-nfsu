#include "menu_mode.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "career_store.h"
#include "core/log.h"
#include "display.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {

// Quick-Race-Modus als Rennart wie -event (freie Fahrt und Mehrspieler fahren wie ein Rundkurs).
const char* event_name(frontend::RaceMode m) {
    switch (m) {
        case frontend::RaceMode::Sprint: return "sprint";
        case frontend::RaceMode::LapKnockout: return "knockout";
        case frontend::RaceMode::Drag: return "drag";
        case frontend::RaceMode::Drift: return "drift";
        default: return "circuit";
    }
}

bool parse_key(const std::string& name, frontend::MenuKey& out) {
    using frontend::MenuKey;
    if (name == "up") out = MenuKey::Up;
    else if (name == "down") out = MenuKey::Down;
    else if (name == "left") out = MenuKey::Left;
    else if (name == "right") out = MenuKey::Right;
    else if (name == "accept" || name == "enter") out = MenuKey::Accept;
    else if (name == "back") out = MenuKey::Back;
    else if (name == "customize") out = MenuKey::Customize;
    else return false;
    return true;
}

}  // namespace

MenuMode::MenuMode(Context& ctx, const ModeRequest& request)
    : ctx_(ctx), menu_(ctx.device.get(), ctx.options.data_dir), car_textures_(ctx.device.get()), border_(ctx.device.get()) {
    try {
        scene_ = std::make_unique<FrontEndScene>(ctx.device.get(), ctx.options.data_dir);
    } catch (const std::exception& e) {
        log_line("Menü: keine Hintergrundszene (%s)", e.what());
    }
    cam_from_ = cam_to_;
    if (ctx.career && ctx.career->career) {
        menu_.flow().set_career(ctx.career->career.get());
        if (request.career_return) menu_.flow().open_underground_menu();
    }
    keys_ = std::move(ctx.menu_keys);
    ctx.menu_keys.clear();
    ctx.audio.play_menu_music();
    log_line("Menü: Hauptmenü geladen");
}

void MenuMode::press_scripted(float dt) {
    if (next_key_ >= keys_.size()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    key_timer_ = 0.8f;
    const std::string& k = keys_[next_key_++];
    frontend::MenuKey key;
    if (!parse_key(k, key)) {
        log_line("Menü: unbekannte Taste '%s' in -keys", k.c_str());
        return;
    }
    log_line("Menü: Taste %s", k.c_str());
    menu_.press(key);
}

void MenuMode::update(float dt) {
    press_scripted(dt);
    menu_.handle_input(ctx_.window);
    menu_.update(dt);
    update_car(dt);
    update_camera(dt);
    if (menu_.flow().take_save_request() && ctx_.career) ctx_.career->save();
    if (auto s = menu_.flow().take_career_start()) {
        start_career_race(*s);
        return;
    }
    if (auto r = menu_.take_race_request()) {
        log_line("Menü: Rennen Modus %d, Strecke %d%s", int(r->mode), r->track_id, r->reverse ? ", rückwärts" : "");
        ModeRequest next;
        next.mode = "race";
        next.track = std::to_string(r->track_id);
        next.reverse = r->reverse;
        next.from_menu = true;
        next.event = event_name(r->mode);
        next.car = r->car;
        next.has_levels = true;
        next.levels = r->levels;
        request(next);
    }
}

// Auto der Hintergrundszene: im Hauptmenü FE_SKYLINE (Screen_MU_Main_PC 0x4b2c30, hier der SKYLINE mit Serienlack),
// in der Autowahl das gewählte Auto. Tempo der Straße: 50 km/h im Hauptmenü, 20 in der Autowahl (0x4ae222..).
void MenuMode::update_car(float dt) {
    const frontend::FrontEndFlow& flow = menu_.flow();
    const bool selecting = flow.shows_car() && !flow.car().empty();
    if (scene_) scene_->motion().update(dt, selecting ? 20.0f : 50.0f);
    const bool underground = flow.screen() == frontend::FrontEndFlow::Screen::UgMenu ||
                             flow.screen() == frontend::FrontEndFlow::Screen::UgMap ||
                             flow.screen() == frontend::FrontEndFlow::Screen::UgBriefing;
    const std::string wanted = selecting ? flow.car()
                               : underground && ctx_.career && ctx_.career->career && !ctx_.career->career->car().empty()
                                   ? ctx_.career->career->car()
                                   : std::string("SKYLINE");
    if (wanted == car_name_ && car_) return;
    car_name_ = wanted;
    try {
        if (!catalog_) {
            catalog_ = std::make_unique<CarCatalog>(ctx_.options.data_dir);
            catalog_->upload_textures(car_textures_);
        }
        car_ = std::make_unique<CarModel>(ctx_.device.get(), car_textures_, assemble_car(*catalog_, wanted));
    } catch (const std::exception& e) {
        log_line("Menü: Auto %s nicht ladbar (%s)", wanted.c_str(), e.what());
        car_.reset();
    }
}

// Karriererennen (Career::StartEvent 0x5a0ce0 und StartRaceFromEvent 0x4b5df0): erste Etappe (Turniere fahren in
// Meilenstein 1 nur sie), Rennart umgerechnet, Runden, Richtung, Gegnerzahl, Schwierigkeit; Time-Trial als Sprint
// allein gegen das Zeitlimit (Ersatz bis Meilenstein 2). Spielerauto ist das Karriereauto.
void MenuMode::start_career_race(const frontend::CareerStart& start) {
    Career& c = *ctx_.career->career;
    const CareerEvent* e = c.event(start.event_id);
    if (!e || e->stages.empty()) {
        log_line("Menü: Karriere-Event %u ohne Etappe", start.event_id);
        return;
    }
    c.set_difficulty(start.difficulty);
    c.start_event(e->id);
    const CareerStage& stage = e->stages.front();
    ModeRequest next;
    next.mode = "race";
    next.track = std::to_string(stage.track);
    next.reverse = stage.reverse != 0;
    next.from_menu = true;
    next.event = career_mode_event_name(e->mode);
    next.car = c.car();
    next.career_event = int(e->id);
    next.difficulty = start.difficulty;
    next.laps = stage.laps > 0 ? stage.laps : 1;
    next.opponents = e->mode == 4 ? 0 : int(e->opponents.size());
    next.time_limit = e->mode == 4 ? e->time_limit[start.difficulty] : 0;
    log_line("Menü: Karriere Event %u, Strecke %d%s, %s, %d Runde(n), %d Gegner, Schwierigkeit %d", e->id,
             stage.track, next.reverse ? " rückwärts" : "", next.event.c_str(), next.laps, next.opponents,
             start.difficulty);
    request(next);
}

// Kamera: Hauptmenü fest auf Preset 0, Autowahl auf dem Standard-Orbit; Wechsel mit weichem Übergang
// s = (sin(t/T * 180 - 90) + 1) / 2 (SelectCarCameraMover 0x4870c0, Zustand 0/2).
void MenuMode::update_camera(float dt) {
    const bool selecting = menu_.flow().shows_car();
    const FeCameraParams goal = selecting ? FeCameraParams::orbit() : FeCameraParams::preset0();
    if (goal.yaw != cam_to_.yaw || goal.fov != cam_to_.fov) {
        const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
        cam_from_ = FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
        cam_to_ = goal;
        cam_duration_ = fe_camera_transition_seconds(cam_from_, cam_to_);
        cam_t_ = 0;
    }
    cam_t_ = std::min(cam_t_ + dt, cam_duration_);
}

// Das ganze Menü (Auto und FEng) liegt im 4:3-Rechteck der Oberfläche, außen die Ränder (BorderFill).
void MenuMode::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
    const int sw = ctx_.device.width(), sh = ctx_.device.height();
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    if (scene_ || car_) {
        // Viewport = sichtbarer Teil des Rechtecks. Ragt es über (aufgerundeter Faktor), wird mittig beschnitten:
        // gleiche Brennweite, Sichtwinkel im Verhältnis sichtbar/ganz kleiner.
        const float x0 = std::max(ui.x, 0.0f), y0 = std::max(ui.y, 0.0f);
        const float vw = std::min(ui.x + ui.w, float(sw)) - x0, vh = std::min(ui.y + ui.h, float(sh)) - y0;
        const D3DVIEWPORT9 vp = {DWORD(x0), DWORD(y0), DWORD(vw), DWORD(vh), 0, 1};
        d3d->SetViewport(&vp);
        const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
        const FeCameraParams cam = FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
        // Sichtwinkel horizontal über das 4:3-Bild: tan(vertikal/2) = tan(horizontal/2) * 3/4.
        const float half_v = std::atan(std::tan(cam.fov * 3.14159265f / 360.0f) * 0.75f);
        const float fov = 2.0f * std::atan(std::tan(half_v) * vh / ui.h);
        CarScene scene;
        scene.view = fe_camera_view(cam);
        scene.projection = Mat4::perspective(fov, vw / vh, 0.1f, 1000.0f);
        scene.lighting = CarLightingScene::FrontEnd;  // Lichttabelle 0x6f3e18, Schatten _SHADOWFE
        if (scene_) scene_->draw(d3d, scene.view, scene.projection);
        if (car_) {
            // Auto bei x = 0, Front nach +x, z = Radradius - Bodenabstand + 0,02 (0x4b18f7..); Räder drehen mit dem
            // Straßenweg (Umfang 2 pi r). ponytail: Radius fest 0,32 m statt aus dem Radteil.
            CarPose pose;
            pose.body.m[3][2] = car_->ground_offset() + 0.02f;
            const float spin = scene_ ? -scene_->motion().distance / 0.32f : 0.0f;
            for (CarWheelPose& w : pose.wheels) w.spin = spin;
            setup_fixed_function(d3d);
            car_->draw(d3d, car_textures_, scene, pose);
        }
        d3d->SetVertexShader(nullptr);
        d3d->SetPixelShader(nullptr);
        const D3DVIEWPORT9 full = {0, 0, DWORD(sw), DWORD(sh), 0, 1};
        d3d->SetViewport(&full);
    }
    menu_.draw(ui);
    border_.draw(ui, sw, sh, ctx_.display.settings().blur_borders);
}

}  // namespace nfsu::app
