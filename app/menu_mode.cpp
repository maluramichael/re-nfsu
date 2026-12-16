#include "menu_mode.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "audio/song_titles.h"
#include "autopilot/autopilot.h"
#include "career_direct.h"
#include "career_store.h"
#include "config/settings.h"
#include "core/log.h"
#include "display.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "movie_mode.h"
#include "platform/window.h"
#include "post_race.h"

namespace nfsu::app {
namespace {

// Quick-Race-Modus als Rennart wie -event (freie Fahrt und Mehrspieler fahren wie ein Rundkurs).
const char* event_name(frontend::RaceMode m) {
    switch (m) {
        case frontend::RaceMode::Sprint:
            return "sprint";
        case frontend::RaceMode::LapKnockout:
            return "knockout";
        case frontend::RaceMode::Drag:
            return "drag";
        case frontend::RaceMode::Drift:
            return "drift";
        default:
            return "circuit";
    }
}

}  // namespace

MenuMode::MenuMode(Context& ctx, const ModeRequest& request)
    : ctx_(ctx), menu_(ctx.device.get(), ctx.options.data_dir), border_(ctx.device.get()) {
    menu_.flow().set_settings(&ctx.settings);
    try {
        scene_ = std::make_unique<FrontEndScene>(ctx.device.get(), ctx.options.data_dir);
    } catch (const std::exception& e) {
        log_line("Menü: keine Hintergrundszene (%s)", e.what());
    }
    cam_from_ = cam_to_;
    if (ctx.career && ctx.career->career) {
        menu_.flow().set_career(ctx.career->career.get());
        // Ohne geladenes Profil beginnt das Menü mit USER PROFILE; nach einem Rennen ist eines geladen.
        menu_.flow().set_profiles(ctx.career->profiles.get());
        if (request.career_return) menu_.flow().open_underground_menu();
    }
    ctx.audio.play_menu_music();
    log_line("Menü: Hauptmenü geladen");
}

void MenuMode::observe(autopilot::Scene& scene) const {
    scene.menu = &menu_.flow();
}

void MenuMode::press_scripted(float dt) {
    if (ctx_.menu_keys.empty()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    key_timer_ = 0.8f;
    const std::string k = ctx_.menu_keys.front();
    ctx_.menu_keys.erase(ctx_.menu_keys.begin());
    // "key:W" ist die Taste W für die Tastenbelegung, die gerade auf eine Eingabe wartet.
    if (k.compare(0, 4, "key:") == 0) {
        log_line("Menü: Eingabe %s", k.c_str());
        menu_.flow().capture_key(parse_key_name(k.substr(4)));
        return;
    }
    // Namenseingabe: "type:Alex" tippt den Namen, "escape" bricht ab.
    if (k.compare(0, 5, "type:") == 0 || k == "escape") {
        log_line("Menü: Eingabe %s", k.c_str());
        for (const char c : k == "escape" ? std::string(1, '\x1b') : k.substr(5)) menu_.flow().type_char(c);
        return;
    }
    frontend::MenuKey key;
    if (!frontend::parse_menu_key(k, key)) {
        log_line("Menü: unbekannte Taste '%s' in -keys", k.c_str());
        return;
    }
    log_line("Menü: Taste %s", k.c_str());
    menu_.press(key);
}

void MenuMode::update(float dt) {
    press_scripted(dt);
    menu_.handle_input(ctx_.window);
    if (const std::optional<int> song = ctx_.audio.take_new_song())
        menu_.flow().show_song(audio::song_info(*song).title, audio::song_info(*song).artist);
    menu_.update(dt);
    static_assert(int(frontend::UiSound::Up) == int(audio::MenuSound::Up) &&
                      int(frontend::UiSound::Right) == int(audio::MenuSound::Right) &&
                      int(frontend::UiSound::Select) == int(audio::MenuSound::Select) &&
                      int(frontend::UiSound::Dialog) == int(audio::MenuSound::Dialog) &&
                      int(frontend::UiSound::Refused) == int(audio::MenuSound::Refused),
                  "frontend::UiSound und audio::MenuSound zählen gleich");
    for (const frontend::UiSound s : menu_.flow().take_ui_sounds())
        ctx_.audio.menu_sound(static_cast<audio::MenuSound>(s));
    update_car(dt);
    update_camera(dt);
    update_options();
    if (menu_.flow().take_save_request() && ctx_.career) ctx_.career->save();
    if (menu_.flow().take_quit_request()) {  // "QUIT TO WINDOWS ?" auf der Profilseite
        ModeRequest quit;
        quit.mode = "quit";
        request(quit);
        return;
    }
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
        next.car_parts = r->parts;
        request(next);
    }
}

// Änderungen aus OPTIONS übernehmen: Ton und nfsu.ini sofort, Fenster über die Hauptschleife beim Verlassen der
// Grafik. In der Tastenbelegung und auf der Profilseite gehört Escape dem Menü und schließt nicht das Fenster.
void MenuMode::update_options() {
    const frontend::OptionsChanges changes = menu_.flow().take_option_changes();
    if (changes.audio) ctx_.audio.set_volumes(ctx_.settings.options);
    if (changes.display) ctx_.display.request(ctx_.settings.display);
    if (changes.save) ctx_.display.save_options(ctx_.settings.options);
    const frontend::Screen screen = menu_.flow().screen();
    ctx_.window.set_escape_closes(screen != frontend::Screen::OptionsControls && screen != frontend::Screen::Profile);
}

// Auto der Hintergrundszene: im Hauptmenü FE_SKYLINE (Screen_MU_Main_PC 0x4b2c30, hier der SKYLINE mit Serienlack),
// sonst das gewählte oder das Karriereauto mit seinen Optikteilen, in der Garage mit der Vorschau. Tempo der Straße:
// 50 km/h im Hauptmenü, 20 in Autowahl und Garage (0x4ae222..).
void MenuMode::update_car(float dt) {
    const frontend::FrontEndFlow& flow = menu_.flow();
    const bool selecting = flow.shows_car();
    if (scene_) scene_->motion().update(dt, selecting ? 20.0f : 50.0f);
    std::string wanted = flow.shown_car();
    CarOptions options;
    if (wanted.empty())
        wanted = "SKYLINE";
    else
        options.parts = flow.shown_parts();
    if (wanted == car_name_ && options.parts == car_parts_ && car_) return;
    car_name_ = wanted;
    car_parts_ = options.parts;
    try {
        if (!catalog_) catalog_ = std::make_unique<CarCatalog>(ctx_.options.data_dir);
        // Neuer Texturspeicher je Auto: sonst sammelt jede probierte Lackfarbe ihre eigene Haut an.
        car_.reset();
        car_textures_ = std::make_unique<TextureCache>(ctx_.device.get());
        catalog_->upload_textures(*car_textures_);
        car_ = std::make_unique<CarModel>(ctx_.device.get(), *car_textures_, assemble_car(*catalog_, wanted, options));
    } catch (const std::exception& e) {
        log_line("Menü: Auto %s nicht ladbar (%s)", wanted.c_str(), e.what());
        car_.reset();
    }
}

// Karriererennen (Career::StartEvent 0x5a0ce0 und StartRaceFromEvent 0x4b5df0): das Rennobjekt anlegen und die erste
// Etappe fahren; die weiteren Etappen startet das Menü nach dem Rennen (post_race.h). Spielerauto ist das
// Karriereauto. Time-Trial als Sprint allein gegen das Zeitlimit (Ersatz).
void MenuMode::start_career_race(const frontend::CareerStart& start) {
    Career& c = *ctx_.career->career;
    const CareerEvent* e = c.event(start.event_id);
    if (!e || e->stages.empty()) {
        log_line("Menü: Karriere-Event %u ohne Etappe", start.event_id);
        return;
    }
    // Story-Film vor dem Rennen (nur vor der ersten Etappe).
    request(with_movies(ctx_.options.data_dir, {e->movie_before},
                        begin_career_event(*ctx_.career, e->id, start.difficulty)));
}

// Kamera: Hauptmenü fest auf Preset 0, Autowahl auf dem Standard-Orbit; Wechsel mit weichem Übergang
// s = (sin(t/T * 180 - 90) + 1) / 2 (SelectCarCameraMover 0x4870c0, Zustand 0/2).
void MenuMode::update_camera(float dt) {
    const bool selecting = menu_.flow().shows_car();
    FeCameraParams goal = selecting ? FeCameraParams::orbit() : FeCameraParams::preset0();
    if (menu_.flow().screen() == frontend::Screen::Garage) {
        // Blick auf das gewählte Teil (eigene Winkel; die Kameras je Kategorie des Spiels sind nicht gelesen).
        switch (menu_.flow().garage().view()) {
            case frontend::GarageView::Front:
                goal.yaw = 222, goal.distance = 5;
                break;
            case frontend::GarageView::Rear:
                goal.yaw = 112, goal.distance = 5;
                break;
            case frontend::GarageView::Side:
                goal.yaw = 168, goal.distance = 5;
                break;
            case frontend::GarageView::Orbit:
                break;
        }
    }
    if (goal.yaw != cam_to_.yaw || goal.fov != cam_to_.fov) {
        const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
        cam_from_ = FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
        cam_to_ = goal;
        cam_duration_ = fe_camera_transition_seconds(cam_from_, cam_to_);
        cam_t_ = 0;
    }
    cam_t_ = std::min(cam_t_ + dt, cam_duration_);
    update_idle_orbit(dt, selecting);
}

// Leerlauf-Orbit (Spezifikation 2.6): zählt nur, wenn die Kamera ruht und nichts gedrückt wird. Die erste Eingabe
// danach übernimmt die Drehung in die Kamera, update_camera fährt dann weich zurück auf den Standard.
void MenuMode::update_idle_orbit(float dt, bool selecting) {
    const unsigned presses = menu_.flow().presses();
    const bool input = presses != seen_presses_;
    seen_presses_ = presses;
    if (selecting && !input && cam_t_ >= cam_duration_) {
        idle_orbit_.update(dt, cam_to_);
        return;
    }
    if (idle_orbit_.yaw != 0 || idle_orbit_.elevation != 0) {
        cam_to_.yaw += idle_orbit_.yaw;
        cam_to_.elevation += idle_orbit_.elevation;
        cam_from_ = cam_to_;
    }
    idle_orbit_.reset();
}

// Die Oberfläche (FEng) liegt im 4:3-Rechteck, außen die Ränder (BorderFill). Auf einem Breitbild füllt die Szene
// dahinter (Werkstatt und Auto) das ganze Bild: gleicher senkrechter Sichtwinkel, seitlich mehr.
void MenuMode::draw() {
    const int sw = ctx_.device.width(), sh = ctx_.device.height();
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    // Titelseite eines Magazins: 4:3 ohne Werkstatt, Auto mit stehenden Rädern vor dem Hintergrundbild.
    const CoverPose* cover = menu_.flow().cover_pose();
    if (cover) menu_.draw_behind(ui);
    // MAGAZINES: Tunnel aus (0x4e9662) und deckender Hintergrund im Paket, also ganz ohne 3D.
    const bool in_3d = (scene_ || car_) && menu_.flow().screen() != frontend::Screen::UgMagazineList;
    const bool wide = !cover && in_3d && sw * kVirtualHeight > sh * kVirtualWidth;
    if (in_3d) draw_stage(ui, cover, wide);
    menu_.draw(ui);
    if (!wide) border_.draw(ui, sw, sh, ctx_.display.settings().blur_borders);
}

void MenuMode::draw_stage(const ScreenRect& ui, const CoverPose* cover, bool wide) {
    IDirect3DDevice9* d3d = ctx_.device.get();
    const int sw = ctx_.device.width(), sh = ctx_.device.height();
    // Viewport = sichtbarer Teil des Rechtecks. Ragt es über (aufgerundeter Faktor), wird mittig beschnitten:
    // gleiche Brennweite, Sichtwinkel im Verhältnis sichtbar/ganz kleiner.
    const float x0 = wide ? 0.0f : std::max(ui.x, 0.0f), y0 = std::max(ui.y, 0.0f);
    const float vw = (wide ? float(sw) : std::min(ui.x + ui.w, float(sw))) - x0;
    const float vh = std::min(ui.y + ui.h, float(sh)) - y0;
    const D3DVIEWPORT9 vp = {DWORD(x0), DWORD(y0), DWORD(vw), DWORD(vh), 0, 1};
    d3d->SetViewport(&vp);
    const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
    FeCameraParams cam = cover ? FeCameraParams::pose(cover->values)
                               : FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
    if (!cover) cam.yaw += idle_orbit_.yaw, cam.elevation += idle_orbit_.elevation;
    // Sichtwinkel horizontal über das 4:3-Bild: tan(vertikal/2) = tan(horizontal/2) * 3/4.
    const float half_v = std::atan(std::tan(cam.fov * 3.14159265f / 360.0f) * 0.75f);
    const float fov = 2.0f * std::atan(std::tan(half_v) * vh / ui.h);
    CarScene scene;
    scene.view = fe_camera_view(cam);
    scene.projection = Mat4::perspective(fov, vw / vh, 0.1f, 1000.0f);
    scene.lighting = CarLightingScene::FrontEnd;  // Lichttabelle 0x6f3e18, Schatten _SHADOWFE
    scene.time = scene_ ? scene_->motion().time : 0.0f;
    if (scene_ && !cover) scene_->draw(d3d, scene.view, scene.projection);
    if (car_) {
        // Auto bei x = 0, Front nach +x, z = Radradius - Bodenabstand + 0,02 (0x4b18f7..); Räder drehen mit dem
        // Straßenweg (Umfang 2 pi r). ponytail: Radius fest 0,32 m statt aus dem Radteil.
        CarPose pose;
        pose.body.m[3][2] = car_->ground_offset() + 0.02f;
        const float spin = scene_ && !cover ? -scene_->motion().distance / 0.32f : 0.0f;
        for (CarWheelPose& w : pose.wheels) w.spin = spin;
        setup_fixed_function(d3d);
        car_->draw(d3d, *car_textures_, scene, pose);
    }
    d3d->SetVertexShader(nullptr);
    d3d->SetPixelShader(nullptr);
    const D3DVIEWPORT9 full = {0, 0, DWORD(sw), DWORD(sh), 0, 1};
    d3d->SetViewport(&full);
}

}  // namespace nfsu::app
