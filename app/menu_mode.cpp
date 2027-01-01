#include "menu_mode.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

#include "autopilot/autopilot.h"
#include "career_direct.h"
#include "career_store.h"
#include "config/settings.h"
#include "core/background.h"
#include "core/file.h"
#include "core/log.h"
#include "display.h"
#include "frontend/feng_text.h"
#include "frontend/teleport.h"
#include "fx/race_effects.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "graphics_wiring.h"
#include "movie_mode.h"
#include "platform/window.h"
#include "post_race.h"
#include "scene/fe_free_look.h"
#include "scripted_mouse.h"

namespace nfsu::app {

MenuMode::MenuMode(Context& ctx, const ModeRequest& request)
    : ctx_(ctx),
      menu_(ctx.device.get(), ctx.options.data_dir, ctx.language.name),
      online_(ctx, menu_.flow()),
      wheel_([&ctx] { return std::make_unique<JoystickSource>(ctx.window.handle()); }),
      border_(ctx.device.get()) {
    menu_.flow().set_settings(&ctx.settings);
    ctx.window.take_mouse();              // a click from before belongs to what was there before
    ctx.window.set_escape_closes(false);  // Escape is Back in the menu, quitting only after a question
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
        if (request.open_briefing)
            menu_.flow().open_briefing(request.open_briefing);
        else if (request.open_garage)
            menu_.flow().open_career_garage();
        else if (request.career_return)
            menu_.flow().open_underground_menu();
    }
    menu_.set_songs(ctx.audio.song_names());
    if (request.online) menu_.flow().open_online();
    if (request.trailers) menu_.flow().open_trailers();
    if (request.splash) menu_.flow().open_splash();
    if (!request.explainer.empty()) menu_.flow().open_mode_list(request.explainer);
    if (!ctx.startup_notice.empty()) {
        menu_.flow().show_notice(frontend::widen(ctx.startup_notice));
        ctx.startup_notice.clear();
    }
    ctx.audio.play_menu_music();
    log_line("Menü: Hauptmenü geladen");
}

MenuMode::~MenuMode() {
    ctx_.window.set_escape_closes(true);
}

void MenuMode::observe(autopilot::Scene& scene) const {
    scene.menu = &menu_.flow();
}

bool MenuMode::request_close() {
    return menu_.flow().request_window_close();
}

void MenuMode::press_scripted(float dt) {
    if (ctx_.menu_keys.empty()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    key_timer_ = 0.8f;
    const std::string k = ctx_.menu_keys.front();
    ctx_.menu_keys.erase(ctx_.menu_keys.begin());
    if (k == "wait") return;
    // "key:W" ist die Taste W für die Tastenbelegung, die gerade auf eine Eingabe wartet.
    if (k.compare(0, 4, "key:") == 0) {
        log_line("Menü: Eingabe %s", k.c_str());
        menu_.flow().capture_key(parse_key_name(k.substr(4)));
        return;
    }
    if (press_scripted_mouse(ctx_.window, k, ctx_.display.ui_rect(ctx_.device))) return;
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

// Hidden and scripted runs and the autopilot leave the wheel of whoever sits at the machine alone.
void MenuMode::update_wheel() {
    const bool person = !background_mode() && ctx_.options.keys.empty() && !ctx_.pad;
    wheel_.update(ctx_.settings.options.vibration && person);
}

void MenuMode::update(float dt) {
    press_scripted(dt);
    menu_.handle_input(ctx_.window);
    update_wheel();
    if (const std::optional<int> song = ctx_.audio.take_new_song()) menu_.show_song(ctx_.audio.song_name(*song));
    menu_.update(dt);
    for (const MenuSound s : menu_.flow().take_ui_sounds()) ctx_.audio.menu_sound(s);
    if (start_movie()) return;  // before the speech of the screen that follows the movie
    speak();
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
    if (const std::optional<std::string> trailer = menu_.flow().take_trailer()) {
        ModeRequest back;
        back.mode = "menu";
        back.trailers = true;
        request(with_movies(ctx_.options.data_dir, ctx_.language, {*trailer}, back));
        return;
    }
    if (auto s = menu_.flow().take_career_start()) {
        start_career_race(*s);
        return;
    }
    if (std::optional<ModeRequest> race = online_.update()) {
        if (ctx_.career) ctx_.career->save();
        request(std::move(*race));
        return;
    }
    if (auto r = menu_.take_race_request()) {
        log_line("Menü: Rennen Modus %d, Strecke %d%s", int(r->mode), r->track_id, r->reverse ? ", rückwärts" : "");
        ModeRequest next;
        next.mode = "race";
        next.track = std::to_string(r->track_id);
        next.reverse = r->reverse;
        next.from_menu = true;
        next.event = race_event_name(r->mode);
        next.car = r->car;
        next.has_levels = true;
        next.levels = r->upgrades.level;
        next.junkman = r->upgrades.junkman;
        next.turbo_brand = r->turbo_brand;
        next.car_parts = r->parts;
        next.options = r->options;
        if (!r->series.empty()) next = first_series_race(ctx_, next, r->series);
        if (r->second) next.second = SecondPlayer{r->second->car, r->second->upgrades, r->second->parts};
        request(next);
    }
}

// Movies the menu itself asks for: before the first visit of the garage, and the one of an event after its reward.
bool MenuMode::start_movie() {
    const std::optional<frontend::MenuMovie> movie = menu_.flow().take_movie_request();
    if (!movie) return false;
    ModeRequest back;
    back.mode = "menu";
    back.career_return = !movie->tutorial && !movie->splash;
    back.splash = movie->splash;
    if (movie->tutorial) back.explainer = movie->name;
    back.open_garage = movie->garage;
    back.open_briefing = movie->briefing;
    const ModeRequest next = with_movies(ctx_.options.data_dir, ctx_.language, {movie->name}, back);
    if (next.mode != "movie") return false;  // no such file: the menu already shows what follows
    if (menu_.flow().take_save_request() && ctx_.career) ctx_.career->save();
    request(next);
    return true;
}

// Speech of the screens: a "screen" line is spoken once per career, remembered in the save game.
void MenuMode::speak() {
    for (const std::string& cue : menu_.flow().take_speech_cues()) {
        if (cue == "leave") {
            ctx_.audio.leave_speech_screen();
            continue;
        }
        const bool once = cue.compare(0, 7, "screen ") == 0;
        Career* career = ctx_.career ? ctx_.career->career.get() : nullptr;
        if (once && (!career || career->speech_heard(cue.substr(7)))) continue;
        if (ctx_.audio.say(cue) && once) {
            career->mark_speech_heard(cue.substr(7));
            ctx_.career->save();
        }
    }
}

// Änderungen aus OPTIONS übernehmen: Ton und Datei (Profil oder nfsu.ini) sofort, Fenster über die Hauptschleife beim
// Verlassen der Grafik.
void MenuMode::update_options() {
    const frontend::OptionsChanges changes = menu_.flow().take_option_changes();
    if (changes.audio) ctx_.audio.set_volumes(ctx_.settings.options);
    if (changes.songs) ctx_.audio.set_songs(ctx_.settings.options);
    if (changes.preview) ctx_.audio.preview_song(*changes.preview);
    if (changes.preview_end) ctx_.audio.end_preview();
    if (changes.display) ctx_.display.request(ctx_.settings.display);
    if (changes.live_display) ctx_.display.request_live(ctx_.settings.display);
    if (changes.save) {
        save_options(ctx_);
        ctx_.display.save_graphics(ctx_.settings.graphics);
    }
}

// Auto der Hintergrundszene: auf der Profilseite und beim ersten Besuch des Hauptmenüs der Preset-Ride FE_SKYLINE
// (Screen_MU_UG_NewOrLoad_PC2 0x417700, Screen_MU_Main_PC 0x4b2c30 mit DAT_0078eb10), sonst das gewählte oder das
// Karriereauto mit seinen Optikteilen, in der Garage mit der Vorschau. Tempo der Straße: 50 km/h im Hauptmenü,
// 20 in Autowahl und Garage (0x4ae222..). Another car drives in after the old one has left; new parts of the same car
// appear at once.
void MenuMode::update_car(float dt) {
    const frontend::FrontEndFlow& flow = menu_.flow();
    const bool selecting = flow.shows_car();
    // km/h, 0x6b6b28 to 0x6b6b30 in Speed.exe 1.4
    const float road_speed = flow.garage().choosing_rims() ? 1.0f : selecting ? 20.0f : 50.0f;
    if (scene_) scene_->motion().update(dt, road_speed);
    std::string wanted = flow.shown_car();
    CarOptions options;
    options.lod = car_detail_lod(ctx_.settings.graphics);
    const std::optional<CarPreset>& showroom = flow.showroom_preset();
    const bool profile = flow.screen() == frontend::Screen::Profile;
    if (profile && showroom) {
        wanted = showroom->car;
        options.parts = showroom->parts;
    } else if (!wanted.empty()) {
        options.parts = flow.shown_parts(), options.brake_level = flow.shown_brake_level();
        options.engine_level = flow.shown_upgrades().level[size_t(kEnginePath)];
    } else if (car_) {
        wanted = car_name_, options.parts = car_parts_, options.brake_level = car_brake_level_;
        options.engine_level = car_engine_level_;
    } else if (showroom) {
        wanted = showroom->car;
        options.parts = showroom->parts;
    } else {
        wanted = "SKYLINE";
    }
    const bool other = wanted != car_name_ || (selecting && flow.car_choice() != car_choice_);
    // Update before the request: the camera has to turn to the departing car first (update_camera, this frame).
    const bool gone = swap_.update(dt, cam_t_ >= cam_duration_);
    if (flow.cover_pose())
        swap_ = FeCarSwap();  // a magazine cover shows its car at once
    else if (other && scene_ && swap_.state == FeCarSwap::State::Idle) {
        // The dramatic preset of the main menu does not lower (0x487cc0 does nothing in state 1).
        lower_ = !(cam_to_ == FeCameraParams::preset0());
        swap_.request(car_ != nullptr);
    }
    // While the old car leaves it stays as it is.
    if (swap_.state == FeCarSwap::State::Waiting || swap_.state == FeCarSwap::State::Leaving) return;
    // A further change while the new car drives in waits until it has arrived.
    if (swap_.state == FeCarSwap::State::Entering && car_ && other && !gone) return;
    if (gone || other || options.lod != car_lod_ || options.parts != car_parts_ ||
        options.brake_level != car_brake_level_ || options.engine_level != car_engine_level_ || !car_)
        load_car(wanted, options);
}

void MenuMode::load_car(const std::string& wanted, const CarOptions& options) {
    car_choice_ = menu_.flow().car_choice();
    if (wanted == car_name_ && options.lod == car_lod_ && options.parts == car_parts_ &&
        options.brake_level == car_brake_level_ && options.engine_level == car_engine_level_ && car_)
        return;
    car_name_ = wanted;
    car_lod_ = options.lod;
    log_line("Menu: loading %s at LOD %d", wanted.c_str(), car_lod_);
    car_parts_ = options.parts;
    car_brake_level_ = options.brake_level;
    car_engine_level_ = options.engine_level;
    car_lights_.clear();
    try {
        if (!catalog_) catalog_ = std::make_unique<CarCatalog>(ctx_.options.data_dir);
        // Neuer Texturspeicher je Auto: sonst sammelt jede probierte Lackfarbe ihre eigene Haut an.
        car_.reset();
        car_textures_ = std::make_unique<TextureCache>(ctx_.device.get());
        catalog_->upload_textures(*car_textures_);
        const CarAssembly assembly = assemble_car(*catalog_, wanted, options);
        car_ = std::make_unique<CarModel>(ctx_.device.get(), *car_textures_, assembly);
        std::vector<uint32_t> solids(assembly.solids.size());
        std::transform(assembly.solids.begin(), assembly.solids.end(), solids.begin(),
                       [](const Solid& s) { return s.hash; });
        car_lights_ = fx::load_car_markers(path_join(ctx_.options.data_dir, "Cars"), assembly.car, solids).lights;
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
    request(with_movies(ctx_.options.data_dir, ctx_.language, {movie_before_race(*e)},
                        begin_career_event(*ctx_.career, e->id, start.difficulty)));
}

// The pages on which 0x4b0c00 listens to the mouse (names at 0x707020). Of our pages with a car only these are not
// among them, and an open question blocks it.
static bool can_look_around(const frontend::FrontEndFlow& flow) {
    if (!flow.shows_car() || flow.dialog()) return false;
    const std::string& page = flow.player().package().name;
    return page != "MU_PerformanceStats.fng" && page != "MU_UG_TradeCarConfirm.fng" &&
           page != "MU_UG_JunkmanGiveth.fng";
}

// Camera of the screen: main menu fixed on preset 0, car selection on the standard orbit, garage on the part being
// browsed. The angles per part are our own (the original has a table by part type, 0x6fb0b0, not copied). While the
// car changes the orbit camera moves as in 0x487cc0 / 0x487da0.
FeCameraParams MenuMode::camera_goal() const {
    const frontend::FrontEndFlow& flow = menu_.flow();
    if (!flow.shows_car()) return FeCameraParams::preset0();  // dramatic preset: the camera does not follow
    FeCameraParams goal = FeCameraParams::orbit();
    if (swap_.state == FeCarSwap::State::Waiting && lower_) {
        goal.elevation = std::max(95.0f, cam_to_.elevation);
        goal.yaw = 55;
        return goal;
    }
    if (swap_.state == FeCarSwap::State::Leaving) {
        goal.elevation = 115;
        goal.yaw = 0;
        return goal;
    }
    auto pose = [&](float yaw, float elevation, float distance, Vec3 target) {
        goal.yaw = yaw, goal.elevation = elevation, goal.distance = distance, goal.target = target;
    };
    switch (flow.car_view()) {
        case frontend::GarageView::Front:
            pose(222, 93, 5, goal.target);
            break;
        case frontend::GarageView::Rear:
            pose(112, 93, 5, goal.target);
            break;
        case frontend::GarageView::Side:
            pose(170, 92, 5.2f, goal.target);
            break;
        case frontend::GarageView::Hood:
            pose(250, 112, 4.6f, {0.9f, 0, 0.8f});
            break;
        case frontend::GarageView::Roof:
            pose(200, 115, 5, {0, 0, 1});
            break;
        case frontend::GarageView::Spoiler:
            pose(105, 101, 5.3f, {-1.3f, 0, 0.9f});
            break;
        case frontend::GarageView::Wheel:
            pose(160, 91, 3.6f, {1.1f, 0.6f, 0.4f});
            goal.offset = {0, 0.25f, 0};
            break;
        case frontend::GarageView::Exhaust:
            pose(108, 91, 3.8f, {-1.6f, 0.2f, 0.45f});
            goal.offset = {0, 0.35f, 0};
            break;
        case frontend::GarageView::Headlight:
            pose(248, 92, 3.8f, {1.6f, 0.2f, 0.65f});
            goal.offset = {0, 0.4f, 0};
            break;
        case frontend::GarageView::Orbit:
            break;
    }
    return goal;
}

// Wechsel mit weichem Übergang s = (sin(t/T * 180 - 90) + 1) / 2 (SelectCarCameraMover 0x4870c0, Zustand 0/2).
void MenuMode::update_camera(float dt) {
    const bool selecting = menu_.flow().shows_car();
    const FeCameraParams goal = camera_goal();
    look_around(goal, dt);
    if (!free_look_from_ && !(goal == cam_to_)) {
        const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
        cam_from_ = FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
        cam_to_ = goal;
        // Car change: twice the time when lowering, 3.2 times when following (0x6b6d58, 0x6b6d5c).
        const float factor = swap_.state == FeCarSwap::State::Waiting && lower_ ? 2.0f
                             : swap_.state == FeCarSwap::State::Leaving         ? 3.2f
                                                                                : 1.0f;
        cam_duration_ = factor * fe_camera_transition_seconds(cam_from_, cam_to_);
        // The new car drives in on the standard view: hard cut (0x487e20).
        cam_t_ = 0;
        if (selecting && swap_.state == FeCarSwap::State::Entering && swap_.t == 0) cam_t_ = cam_duration_;
    }
    cam_t_ = std::min(cam_t_ + dt, cam_duration_);
    update_idle_orbit(dt, selecting && swap_.state == FeCarSwap::State::Idle);
}

// Dragging turns the camera, the wheel only leaves the view of a part: the original limits the distance to 6 at both
// ends (0x6b6d28, 0x6b6d2c). It begins when no move is under way (states 0 and 2 of the mover) and ends with another
// view. The view of a part comes back with every step in its list (0x4b0150).
void MenuMode::look_around(const FeCameraParams& goal, float dt) {
    const frontend::FrontEndFlow& flow = menu_.flow();
    const bool part_again = flow.car_view() != frontend::GarageView::Orbit && flow.presses() != seen_presses_;
    if (free_look_from_ && (part_again || !(goal == *free_look_from_))) free_look_from_.reset();
    const frontend::MenuPointer& mouse = menu_.pointer();
    const bool steered = mouse.wheel || mouse.drag_x != 0 || mouse.drag_y != 0;
    const bool at_rest =
        cam_t_ >= cam_duration_ && swap_.state == FeCarSwap::State::Idle && (free_look_from_ || goal == cam_to_);
    if (steered && at_rest && can_look_around(flow)) {
        take_over_idle_orbit();
        free_look_from_ = goal;
        cam_to_ = fe_camera_turned(cam_to_, mouse.drag_x, mouse.drag_y);
    }
    if (free_look_from_) cam_from_ = cam_to_ = fe_camera_settled(cam_to_, dt);
}

// Idle orbit (0x4b0a48): counts only while the camera rests and nothing is pressed. The first input after it takes the
// turn over into the camera, then update_camera moves softly back to the standard. The view of a part does not turn,
// there only a free look ends.
void MenuMode::update_idle_orbit(float dt, bool selecting) {
    const unsigned presses = menu_.flow().presses();
    const bool input = presses != seen_presses_;
    seen_presses_ = presses;
    if (selecting && !input && cam_t_ >= cam_duration_) {
        if (menu_.flow().car_view() == frontend::GarageView::Orbit) {
            idle_orbit_.update(dt, cam_to_);
        } else {
            idle_orbit_.idle += dt;
            if (idle_orbit_.active()) free_look_from_.reset();
        }
        return;
    }
    take_over_idle_orbit();
}

void MenuMode::take_over_idle_orbit() {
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
    // MAGAZINES (tunnel off, 0x4e9662) and the title page have an opaque background in the package: no 3D at all.
    const frontend::Screen screen = menu_.flow().screen();
    const bool opaque = screen == frontend::Screen::UgMagazineList || screen == frontend::Screen::Splash;
    const bool in_3d = (scene_ || car_) && !opaque;
    const float dt = float(ctx_.now - std::exchange(last_draw_s_, ctx_.now));
    const GraphicsSettings& graphics = ctx_.settings.graphics;
    // Speed.exe 1.4, 0x409580: the main view applies 0x409b70 with Light Glow and Light Trails on.
    const bool streaks = in_3d && scene_ && !cover && graphics.light_glow && graphics.light_streaks &&
                         scene_->begin_light_streaks(ctx_.device.get(), clear_color(), dt);
    if (!streaks) {
        if (scene_) scene_->reset_light_streaks();
        if (in_3d) enhanced_.begin(*ctx_.device.get(), clear_color());
    }
    if (cover) menu_.draw_behind(ui);
    const bool wide = !cover && in_3d && sw * kVirtualHeight > sh * kVirtualWidth;
    if (in_3d) draw_stage(ui, cover, wide);
    if (streaks)
        scene_->end_light_streaks();
    else
        enhanced_.end(*ctx_.device.get());
    menu_.draw(ui);
    if (!wide) border_.draw(ui, sw, sh, ctx_.display.settings().blur_borders);
    if (ctx_.window.own_pointer()) menu_.draw_pointer(menu_.pointer(), ui);
}

void MenuMode::draw_tunnel_passes(CarScene& scene, const FeView& view, const CarPose& pose) {
    GfxDevice* d3d = ctx_.device.get();
    const GraphicsSettings& graphics = ctx_.settings.graphics;
    if (car_ && graphics.car_reflection > 0) {
        // Environment map of the car (views 10..15): the road TRFE_ROAD02_Y and the lamps.
        try {
            if (!environment_) environment_ = std::make_unique<CarEnvironment>(d3d);
            const bool world = graphics.world_env_map;
            environment_->render(
                d3d, {pose.body.m[3][0], 0, 1}, scene.view,
                [&](const Mat4& v, const Mat4& p, int) {
                    if (!world) return;
                    scene_->draw_environment(d3d, {v, p, float(environment_->edge())});
                },
                0xff000000, graphics.car_reflection);
            scene.environment = environment_.get();
        } catch (const std::exception& e) {
            log_line("Menü: keine Cubemap (%s)", e.what());
        }
    }
    // Wet road: the car mirrored at the road (z = -h, m22 = -1), without shadow (0x4b1760, 0x570950).
    scene_->draw_reflection(d3d, view, [&] {
        if (!car_) return;
        CarPose mirrored = pose;
        mirrored.body.m[2][2] = -1;
        mirrored.body.m[3][2] = -mirrored.body.m[3][2];
        CarScene below = scene;
        below.shadow = false;
        car_->draw(d3d, *car_textures_, below, mirrored);
    });
}

void MenuMode::draw_car_flares(const FeView& view, const CarPose& pose) {
    const bool traffic = false;
    std::vector<fx::FlareLight> lights;
    const std::optional<CarSlot> tried = menu_.flow().tried_part();
    for (const fx::CarLightMarker& m : car_lights_) {
        // 0x56db4c: the lamps that are being chosen do not glow, so one sees their shape.
        if (tried == (m.type == 0 ? CarSlot::Headlight : CarSlot::Brakelight)) continue;
        fx::FlareLight l;
        l.position = m.position + Vec3{pose.body.m[3][0], 0, pose.body.m[3][2]};
        l.direction = normalize(m.direction);
        l.type = m.type;
        l.intensity = fx::car_light_intensity(m.type, 0.0f, traffic);  // 1.0 front, 0.7 rear
        lights.push_back(l);
    }
    scene_->draw_flares(ctx_.device.get(), view, lights);
}

void MenuMode::draw_stage(const ScreenRect& ui, const CoverPose* cover, bool wide) {
    GfxDevice* d3d = ctx_.device.get();
    const int sw = ctx_.device.width(), sh = ctx_.device.height();
    // Viewport = sichtbarer Teil des Rechtecks. Ragt es über (aufgerundeter Faktor), wird mittig beschnitten:
    // gleiche Brennweite, Sichtwinkel im Verhältnis sichtbar/ganz kleiner.
    const float x0 = wide ? 0.0f : std::max(ui.x, 0.0f), y0 = std::max(ui.y, 0.0f);
    const float vw = (wide ? float(sw) : std::min(ui.x + ui.w, float(sw))) - x0;
    const float vh = std::min(ui.y + ui.h, float(sh)) - y0;
    d3d->set_viewport({int(x0), int(y0), int(vw), int(vh)});
    const float s = (std::sin((cam_t_ / cam_duration_) * 3.14159265f - 1.5707963f) + 1) * 0.5f;
    FeCameraParams cam = cover ? FeCameraParams::pose(cover->values)
                               : FeCameraParams::blend(cam_from_, cam_to_, cam_t_ >= cam_duration_ ? 1.0f : s);
    if (!cover) cam.yaw += idle_orbit_.yaw, cam.elevation += idle_orbit_.elevation;
    // Sichtwinkel horizontal über das 4:3-Bild: tan(vertikal/2) = tan(horizontal/2) * 3/4.
    const float half_v = std::atan(std::tan(cam.fov * 3.14159265f / 360.0f) * 0.75f);
    const float fov = 2.0f * std::atan(std::tan(half_v) * vh / ui.h);
    CarScene scene;
    // While the old car leaves, the camera looks after it (state 2 of the mover, P12 = x of the car).
    if (!cover && swap_.state == FeCarSwap::State::Leaving) cam.target.x += swap_.x;
    scene.view = fe_camera_view(cam);
    scene.projection = Mat4::perspective(fov, vw / vh, 0.1f, 1000.0f);
    scene.lighting = CarLightingScene::FrontEnd;  // Lichttabelle 0x6f3e18, Schatten _SHADOWFE
    scene.shadow = car_shadow_level(ctx_.settings.graphics);
    scene.time = scene_ ? scene_->motion().time : 0.0f;

    // Auto bei x = 0, Front nach +x, z = Radradius - Bodenabstand + 0,02 (0x4b18f7..); Räder drehen mit dem
    // Straßenweg (Umfang 2 pi r). ponytail: Radius fest 0,32 m statt aus dem Radteil.
    CarPose pose;
    if (car_) {
        pose.body.m[3][0] = cover ? 0.0f : swap_.x;
        pose.body.m[3][2] = car_->ground_offset() + 0.02f;
        const float spin = scene_ && !cover ? -(scene_->motion().distance + swap_.travel) / 0.32f : 0.0f;
        for (CarWheelPose& w : pose.wheels) w.spin = spin;
    }
    const bool tunnel = scene_ && !cover;  // magazine covers: no tunnel, no flares (0x4e9540, 0x570c70)
    const FeView view{scene.view, scene.projection, vw};
    if (tunnel) {
        draw_tunnel_passes(scene, view, pose);
        scene_->draw(d3d, view);
    }
    if (car_) {
        car_->draw(d3d, *car_textures_, scene, pose);
    }
    if (tunnel && ctx_.settings.graphics.light_glow) draw_car_flares(view, pose);
    d3d->set_viewport({0, 0, sw, sh});
}

}  // namespace nfsu::app
