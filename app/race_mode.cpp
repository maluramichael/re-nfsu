#include "race_mode.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "autopilot/autopilot.h"
#include "career_store.h"
#include "config/settings.h"
#include "core/file.h"
#include "core/log.h"
#include "display.h"
#include "game/career_race.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "net_play.h"
#include "platform/os.h"
#include "platform/window.h"
#include "quick_race_setup.h"
#include "race_sound_input.h"
#include "scene/world_effects.h"
#include "scene_util.h"
#include "scripted_mouse.h"

namespace nfsu::app {
namespace {

constexpr float kScriptKeyPause = 0.8f;  // -keys: Abstand zwischen zwei Tasten wie im Menü
constexpr float kFinishLinger = 4.0f;    // Sekunden nach dem Ziel bis zum Ergebnis
const char* const kOpponentPaints[] = {"GLOSS_L1_COLOR01", "GLOSS_L1_COLOR03", "GLOSS_L1_COLOR07"};

CarAssembly assemble(const CarCatalog& catalog, const std::string& car, const std::string& paint,
                     const std::string& rim, const CarPartChoices& parts, int brake_level) {
    CarOptions o;
    o.brake_level = brake_level;
    if (!paint.empty()) o.paint = paint;
    o.rim = rim;
    o.parts = parts;  // Preset des Gegners oder Optik aus der Garage
    try {
        return assemble_car(catalog, car, o);
    } catch (const std::exception& e) {
        log_line("Rennen: %s mit Lack '%s', Felge '%s' geht nicht (%s), nehme Serie", car.c_str(), paint.c_str(),
                 rim.c_str(), e.what());
        return assemble_car(catalog, car, CarOptions());
    }
}

}  // namespace

RaceSession::RaceSession(Context& ctx, const ModeRequest& request)
    : ctx_(ctx),
      track_id_(std::atoi(request.track.c_str())),
      reverse_(request.reverse),
      from_menu_(request.from_menu),
      event_(request.event),
      request_(request),
      textures_(ctx.device.get()) {
    const Options& opt = ctx.options;
    GfxDevice* d3d = ctx.device.get();
    for (bool& k : keys_) k = true;
    ctx.window.set_escape_closes(false);

    catalog_ = std::make_unique<CarCatalog>(opt.data_dir);
    const CarCatalog& catalog = *catalog_;
    RaceSetup setup;
    const CareerRun* run = request.career && ctx.career ? ctx.career->run.get() : nullptr;
    if (ctx.net) {
        setup = netrace::make_race_setup(ctx.net->game());
    } else if (run) {
        setup = career_race_setup(*run, request.levels, request.junkman);
    } else if (request.series) {
        setup = career_race_setup(*request.series, request.levels, request.junkman);
    } else {
        setup = quick_race_setup(opt, request, catalog);
    }
    if (request.options) {
        const bool own_laps = !request.series && !setup.knockout && setup.mode != DriveMode::Drag;
        apply_quick_race_options(*request.options, own_laps, setup);
    }
    setup.autodrive = opt.autodrive;
    const GameOptions& chosen = ctx.settings.options;  // OPTIONS-Menü bzw. nfsu.ini
    input_.set_automatic(!chosen.manual_transmission);
    input_.set_shift_assist(chosen.shift_assist);
    // The computer drives with the aids on: its driving is tuned to them.
    computer_drives_ = opt.autodrive || opt.autopilot;
    setup.stability_control = chosen.stability_control || computer_drives_;
    if (!ctx.net) setup.over_car = {opt.over_power, opt.over_grip};  // Entwicklerschalter -overcar, nur Spielerauto
    if (opt.autopilot && !opt.over_car_given) setup.over_car = autopilot_car(setup.mode);
    setup.tune = opt.tune;
    // -traffic geht vor Event und nfsu.ini; traffic = off lässt nur die Autos weg.
    if (opt.traffic >= 0 && !ctx.net)
        setup.traffic_level = race_traffic_level(setup.traffic_level, setup.mode == DriveMode::Drift, opt.traffic);
    setup.traffic_cars = !ctx.net && (opt.traffic >= 0 || ctx.settings.traffic);
    // Zufall (Startplätze im Drag 0x4b4610, Verkehr): Prüfläufe starten fest. Der Wert kommt nicht aus der Uhr
    // (core/frame_clock.h ist die einzige Zeitquelle).
    static uint32_t races = 0;
    const bool repeatable = opt.fixed_dt > 0 || !opt.shot_path.empty() || opt.quit_after > 0;
    if (!ctx.net) setup.seed = repeatable ? uint32_t(track_id_) : GetCurrentProcessId() * 31u + ++races;
    if (setup.mode == DriveMode::Drag) input_.set_automatic(false);  // im Drag immer Handschaltung (0x4b56ac)
    sim_ = std::make_unique<RaceSimulation>(opt.data_dir, setup);
    log_line("Rennen: Art %s, Schwierigkeit %d, Verkehrsstufe %d (%u Autos)", event_.c_str(), setup.difficulty,
             setup.traffic_level, sim_->traffic() ? unsigned(sim_->traffic()->size()) : 0u);

    city_ = std::make_unique<City>(d3d, textures_, opt.data_dir, track_id_);
    catalog.upload_textures(textures_);
    std::vector<std::vector<uint32_t>> car_solids;
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        const SimRacer& r = sim_->racer(k);
        const bool human = k == 0;
        const netrace::CarDescription* net_car = ctx.net ? &ctx.net->car_of_racer(k) : nullptr;
        const std::string paint = net_car                           ? net_car->paint
                                  : human && request.car == opt.car ? opt.paint
                                  : human                           ? ""
                                                                    : kOpponentPaints[(k - 1) % 3];
        const std::string rim = net_car ? net_car->rim : human && request.car == opt.car ? opt.rim : "";
        // Karrieregegner tragen Lack und Anbauteile ihres Presets.
        const CarPreset* preset = run && !human && k < run->entrants().size()
                                      ? find_car_preset(ctx.career->presets, run->entrants()[k].preset)
                                      : nullptr;
        const CarPartChoices parts = net_car  ? net_car->parts
                                     : human  ? request.car_parts
                                     : preset ? preset->parts
                                              : CarPartChoices();
        // Upgraded discs come with the brake upgrade of a player's car; the AI wears the part of its preset.
        const int brake_level = human || net_car ? r.upgrades.level[size_t(kBrakePath)] : 0;
        const CarAssembly assembly = assemble(catalog, r.car, paint, rim, parts, brake_level);
        if (human && !parts.empty())
            log_line("Rennen: Spielerauto mit %u Optikteilen aus der Garage", unsigned(parts.size()));
        models_.push_back(std::make_unique<CarModel>(d3d, textures_, assembly));
        std::vector<uint32_t> solids;
        solids.reserve(assembly.pieces.size());
        for (const CarPiece& piece : assembly.pieces) solids.push_back(assembly.solids[piece.solid].hash);
        car_solids.push_back(std::move(solids));
        const Vec3 p = r.vehicle->position();
        log_line("Rennen: Platz %u %s bei (%.1f, %.1f, %.1f)%s", unsigned(k), r.car.c_str(), p.x, p.y, p.z,
                 r.ai ? " (KI)" : "");
    }
    if (opt.walls) walls_ = std::make_unique<WallOverlay>(sim_->collision());

    // Effekte: Lichter und Auspuffmarker je Auto. Die Straßenlampen zeichnet City (0x544f30 mit Sektionswahl
    // 0x544e90), deshalb hier kein set_track, sonst lägen sie doppelt im Bild.
    fx_ = std::make_unique<fx::RaceEffects>(d3d, opt.data_dir);
    fx_->load_world_emitters(track_id_);
    for (size_t k = 0; k < sim_->racer_count(); ++k) fx_->add_car(k, sim_->racer(k).car, car_solids[k]);
    load_traffic(d3d);

    const Vehicle& player = *sim_->racer(0).vehicle;
    chase_ = std::make_unique<ChaseCamera>(player.info());
    chase_->set_ground(&sim_->collision());
    chase_->set_jump_road([this](Vec3 position, float speed) {
        if (jump_camera_blocked(track_id_, position)) return std::vector<RoadStep>{};
        const int line = sim_->racer(0).vehicle->performance_class();
        return road_preview(sim_->roads(), sim_->race().route(), {line, position, speed});
    });
    chase_->set_noise(sim_->drag() != nullptr);
    chase_->set_jump_camera_level(chosen.jump_camera);
    choose_camera(chosen);

    hud::HudSettings hud_settings;
    hud_settings.drift = sim_->drift() != nullptr;
    hud_settings.drag = sim_->drag() != nullptr;
    hud_settings.time_style = ctx_.language.time_style;
    hud::apply_hud_options(chosen, hud_settings);
    hud_ = std::make_unique<hud::Hud>(d3d, opt.data_dir, track_id_, hud_settings, ctx_.language.name);
    hud_->set_car(player.info().engine.max_rpm, player.info().engine.redline_rpm);
    if (ctx.net)
        start_net_race();
    else
        countdown_begin_ = clock_;  // RaceSimulation startet den Countdown im Konstruktor

    add_input_sources();
    const UpgradeSpec parts = setup.upgrades ? *setup.upgrades : UpgradeSpec::all(setup.tune);
    RaceSoundSetup sounds;
    sounds.car = {catalog.car(sim_->racer(0).car).index, parts.level[2], parts.level[4], parts.level[7],
                  setup.mode == DriveMode::Drift,        parts.level[3]};
    sounds.player = player_sound_car(*sim_, catalog.cars());
    sounds.engines = engine_cars(*sim_, catalog.cars());
    sounds.ambience = audio::ambience_track(track_id_, city_->stream(), sim_->track().zones);
    ctx.audio.start_race(sounds);
    large_traffic_ = large_traffic(*sim_, catalog.cars());
    ctx.window.set_title("nfsu  |  " + sim_->track_info().name);
    log_line("Rennen: Strecke %d (%s), %d Runde(n)%s, %u Teilnehmer, Stadt %u Sektionen, %u Kollisionspolygone",
             track_id_, sim_->track_info().name.c_str(), sim_->race().lap_target(), reverse_ ? ", rückwärts" : "",
             unsigned(sim_->racer_count()), unsigned(city_->section_count()),
             unsigned(sim_->collision().data().polygons().size()));
}

// Modelle aller Verkehrstypen mit allen Lacken vorab (beim Nachsetzen wechselt der Lack, 0x59b5d0) und die
// Lichter je Verkehrsauto hinter denen der Rennautos.
void RaceSession::load_traffic(GfxDevice* d3d) {
    const Traffic* traffic = sim_->traffic();
    if (!traffic) return;
    traffic_models_ = std::make_unique<TrafficModels>(d3d, textures_, *catalog_);
    for (size_t i = 0; i < traffic->size(); ++i) {
        const TrafficKind& kind = traffic->kinds()[size_t(traffic->car(i).kind)];
        for (const uint8_t paint : kind.paints) traffic_models_->model(kind.car, paint);
        fx_->add_car(sim_->racer_count() + i, kind.car, traffic_models_->solids(kind.car, traffic->car(i).paint));
    }
    log_line("Rennen: Verkehr mit %u Modellen", unsigned(traffic_models_->model_count()));
}

std::vector<TrafficInstance> RaceSession::visible_traffic(const CarScene& scene) const {
    const Traffic* traffic = sim_->traffic();
    if (!traffic || !traffic_models_) return {};
    const Vec3 eye = scene.eye(), forward = scene.forward();
    std::vector<TrafficInstance> cars;
    for (size_t i = 0; i < traffic->size(); ++i) {
        const TrafficCar& c = traffic->car(i);
        if (!traffic->visible(i) || !TrafficModels::visible(c.vehicle->position(), eye, forward)) continue;
        TrafficInstance t;
        t.model = traffic_models_->model(traffic->kinds()[size_t(c.kind)].car, c.paint);
        if (c.state == TrafficState::Hit) {
            t.pose = car_pose_of(*c.vehicle);
        } else {
            t.pose.body = traffic->world_matrix(i);
            for (CarWheelPose& w : t.pose.wheels) w.spin = c.wheel_angle;
        }
        cars.push_back(t);
    }
    return cars;
}

void RaceSession::draw_traffic(GfxDevice* d3d, const CarScene& scene, bool reflected) const {
    std::vector<TrafficInstance> cars = visible_traffic(scene);
    if (cars.empty()) return;
    if (reflected)
        for (TrafficInstance& t : cars) t.pose.body = reflected_placement_matrix(t.pose.body);
    traffic_models_->draw(d3d, scene, cars);
}

// The lamps sit inside the player's own car, so it casts nothing.
void RaceSession::cast_cars(GfxDevice* d3d, const CarScene& scene, const CastPlacer& place) const {
    for (size_t k = 1; k < models_.size(); ++k)
        if (sim_->car_visible(k)) models_[k]->draw_shape(d3d, car_pose_of(*sim_->racer(k).vehicle), place);
    for (const TrafficInstance& t : visible_traffic(scene))
        if (t.model) t.model->draw_shape(d3d, t.pose, place);
}

RaceSession::~RaceSession() {
    ctx_.audio.end_race();
    ctx_.window.set_escape_closes(true);
}

void RaceSession::log_events() {
    for (const RaceEvent& e : sim_->take_events()) {
        add_sound_event(sound_, e);
        const SimRacer* racer =
            e.racer >= 0 && size_t(e.racer) < sim_->racer_count() ? &sim_->racer(size_t(e.racer)) : nullptr;
        const char* who = !racer ? "-" : racer->name.empty() ? racer->car.c_str() : racer->name.c_str();
        switch (e.type) {
            case RaceEventType::Countdown:
                log_line("Rennen: Countdown %d", e.value);
                break;
            case RaceEventType::Go:
                log_line("Rennen: LOS");
                break;
            case RaceEventType::Checkpoint:
                break;
            case RaceEventType::LapCompleted:
                log_line("Rennen: %s Runde %d in %s", who, e.value, frontend::format_result_time(e.time).c_str());
                break;
            case RaceEventType::Finished:
                log_line("Rennen: %s im Ziel, Platz %d, %s", who, e.value,
                         frontend::format_result_time(e.time).c_str());
                break;
            case RaceEventType::KnockedOut:
                log_line("Rennen: %s ausgeschieden, Platz %d, %s", who, e.value,
                         frontend::format_result_time(e.time).c_str());
                break;
            case RaceEventType::WrongWayOn:
                log_line("Rennen: %s Falschfahrt", who);
                break;
            case RaceEventType::WrongWayOff:
                log_line("Rennen: %s wieder richtig", who);
                break;
            case RaceEventType::Retired:
                log_line("Rennen: %s ausgeschieden, %s", who,
                         e.value == kDisconnected      ? "disconnected"
                         : e.value == kDragBlownEngine ? "Motorschaden"
                                                       : "Totalschaden");
                break;
            case RaceEventType::Reset:
                log_line("Rennen: %s zurückgesetzt auf (%.1f, %.1f, %.1f)", who, e.pose.position.x, e.pose.position.y,
                         e.pose.position.z);
                if (e.racer == 0) {
                    chase_->cut();
                    fx_->camera_cut();
                }
                break;
        }
    }
}

bool RaceSession::key_pressed(int vk) {
    const bool down = ctx_.window.key_down(vk);
    const bool edge = down && !keys_[vk & 0xff];
    keys_[vk & 0xff] = down;
    return edge;
}

void RaceSession::add_input_sources() {
    const ControlBindings& bindings = ctx_.settings.options.bindings;
    input_.add_source(std::make_unique<KeyboardSource>(ctx_.window, keyboard_bindings(bindings)));
    // Mit Autopilot kommt statt eines echten Geräts sein Gamepad dazu.
    if (ctx_.pad)
        input_.add_source(std::make_unique<PadSource>(*ctx_.pad));
    else
        input_.add_source(std::make_unique<JoystickSource>(ctx_.window.handle(), bindings));
}

void RaceSession::observe(autopilot::Scene& scene) const {
    scene.race = sim_.get();
    scene.jump_camera = chase_ && chase_->special_mode() != 0;
    scene.pause = paused_ ? pause_.get() : nullptr;
    scene.results = post_ ? post_->flow() : nullptr;
}

// Pausemenü und OPTIONS im Rennen führt frontend/pause_menu; hier Tasten, Ton, Wirkung und Moduswechsel.
void RaceSession::pause() {
    paused_ = true;
    if (!pause_)
        pause_ = std::make_unique<frontend::PauseMenu>(frontend::PauseMenu::load_packages(ctx_.options.data_dir),
                                                       hud_->language(), ctx_.settings, sim_->drag() != nullptr);
    pause_->open();
    pause_->set_mirror_row(!is_chase_pov(chase_->pov()));
    menu_input_.sync(ctx_.window);
    ctx_.window.take_mouse();  // clicks during the race are not meant for the menu
    log_line("Rennen: Pause");
}

void RaceSession::resume() {
    paused_ = false;
    // Die Taste, mit der es weitergeht, darf nicht gleich wieder pausieren oder das Rennen verlassen.
    keys_[VK_ESCAPE] = true;
    back_held_ = true;
    log_line("Rennen: weiter");
}

void RaceSession::update_pause(float dt) {
    // Die aufgenommene Taste bzw. Escape gehören dem Menü, sonst gilt die belegte Pausetaste wie Escape.
    const bool used = menu_input_.poll(ctx_.window, *pause_);
    input_.update();
    if (menu_input_.escaped() || (!used && input_.pressed(GameAction::Pause))) pause_->escape();
    press_scripted(dt);
    pointer_ = frontend::menu_pointer(ctx_.window.take_mouse(), ctx_.display.ui_rect(ctx_.device));
    pause_->point(pointer_, &hud_->fonts());
    pause_->update(dt * 1000.0f);
    for (const frontend::UiSound s : pause_->take_sounds()) ctx_.audio.menu_sound(static_cast<audio::MenuSound>(s));
    apply_options(pause_->take_effects());
    const frontend::OptionsChanges changes = pause_->take_changes();
    if (changes.display) ctx_.display.request(ctx_.settings.display);  // Display, Customize
    if (changes.save) save_options(ctx_);
    switch (pause_->take_action()) {
        case frontend::PauseAction::Resume:
            resume();
            break;
        case frontend::PauseAction::Restart:
            if (net_race_) {
                resume();  // nobody can start the race of the others again
                break;
            }
            request(request_);
            break;
        case frontend::PauseAction::Leave:
            request(request_.career ? leave_career_race(ctx_) : menu_after_race(ctx_));
            break;
        case frontend::PauseAction::Quit:
            request(ModeRequest{"quit", "", false, false});
            break;
        case frontend::PauseAction::None:
            break;
    }
}

ChaseTarget RaceSession::camera_target() const {
    const RacerStatus& racer = sim_->race().racer(0);
    ChaseTarget target = chase_target_of(*sim_->racer(0).vehicle);
    target.wrong_way = racer.wrong_way;
    target.route_distance = racer.sample.distance;
    return target;
}

void RaceSession::choose_camera(const GameOptions& o) {
    chase_->set_pov(o.drive_camera);
    std::optional<DragCamera> cameras;
    if (sim_->drag() && o.drag_cameras) {
        const std::string trackb = "Tracks/TRACKB" + std::to_string(track_id_) + ".lzc";
        std::vector<DragCameraKey> keys =
            load_drag_camera_keys(ChunkFile::load(path_join(ctx_.options.data_dir, trackb)));
        if (!keys.empty()) cameras.emplace(std::move(keys), sim_->race().route().length());
    }
    chase_->set_drag_camera(std::move(cameras));
    chase_->cut();
    chase_->update(camera_target(), 0);
}

// Im Pausemenü geänderte Einstellungen sofort übernehmen.
void RaceSession::apply_options(const frontend::RaceOptionEffects& changed) {
    if (!changed.any()) return;
    const GameOptions& o = ctx_.settings.options;
    if (changed.volumes) ctx_.audio.set_volumes(o);
    if (changed.jump_camera) chase_->set_jump_camera_level(o.jump_camera);
    if (changed.camera) {
        choose_camera(o);  // die neue Ansicht schon hinter dem Menü zeigen
        pause_->set_mirror_row(!is_chase_pov(chase_->pov()));
        fx_->camera_cut();  // new camera position: no speed-blur spike from the old eye
    }
    if (changed.transmission) {
        input_.set_automatic(!o.manual_transmission && !sim_->drag());
        input_.set_shift_assist(o.shift_assist);
    }
    if (changed.stability_control) sim_->set_stability_control(o.stability_control || computer_drives_);
    if (changed.hud) hud_->set_options(o);
    if (changed.bindings) {
        input_.clear_sources();
        add_input_sources();
        input_.update();  // noch gehaltene Tasten gelten nicht als neu gedrückt
    }
}

// -keys im Rennen: "pause" hält an (wie Escape), die übrigen Menütasten gehen ins Pausemenü.
void RaceSession::press_scripted(float dt) {
    if (ctx_.menu_keys.empty()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    const std::string k = ctx_.menu_keys.front();
    if (!paused_ && k != "pause") return;
    key_timer_ = kScriptKeyPause;
    ctx_.menu_keys.erase(ctx_.menu_keys.begin());
    log_line("Rennen: Eingabe %s", k.c_str());
    frontend::MenuKey key;
    if (k == "pause") {
        if (paused_)
            pause_->escape();
        else
            pause();
    } else if (press_scripted_mouse(ctx_.window, k, ctx_.display.ui_rect(ctx_.device))) {
        // done
    } else if (k.compare(0, 4, "key:") == 0) {
        pause_->capture_key(parse_key_name(k.substr(4)));
    } else if (frontend::parse_menu_key(k, key)) {
        pause_->press(key);
    } else {
        log_line("Rennen: unbekannte Taste '%s' in -keys", k.c_str());
    }
}

// Nach dem Ziel übernimmt PostRace (post_race.h).
void RaceSession::update_results(float dt) {
    pointer_ = frontend::menu_pointer(ctx_.window.take_mouse(), ctx_.display.ui_rect(ctx_.device));
    frontend::ResultsKeys keys = post_->point(pointer_, &hud_->fonts());
    keys.up |= key_pressed(VK_UP);
    keys.down |= key_pressed(VK_DOWN);
    keys.left |= key_pressed(VK_LEFT);
    keys.right |= key_pressed(VK_RIGHT);
    keys.accept |= key_pressed(VK_RETURN);
    keys.back |= key_pressed(VK_ESCAPE);
    if (keys.up) ctx_.audio.menu_sound(audio::MenuSound::Up);
    if (keys.down) ctx_.audio.menu_sound(audio::MenuSound::Down);
    if (keys.left) ctx_.audio.menu_sound(audio::MenuSound::Left);
    if (keys.right) ctx_.audio.menu_sound(audio::MenuSound::Right);
    if (keys.accept) ctx_.audio.menu_sound(audio::MenuSound::Select);
    if (keys.back) ctx_.audio.menu_sound(audio::MenuSound::Back);
    if (auto next = post_->update(keys, dt)) request(*next);
}

void RaceSession::update(float dt) {
    if (paused_ || post_) {
        if (paused_)
            update_pause(dt);
        else
            update_results(dt);
        if (net_race_) clock_ += update_net_race({}, dt);
        audio::RaceSoundInput silent;
        silent.paused = true;  // Fahrgeräusche schweigen, die Musik läuft weiter
        audio::EngineFrame engines;
        engines.paused = true;
        ctx_.audio.race_frame(silent, engines, dt);
        update_hud(dt);
        return;
    }
    input_.update();
    // Escape pausiert immer, auch wenn die Pause anders belegt ist.
    if (key_pressed(VK_ESCAPE) || input_.pressed(GameAction::Pause)) {
        pause();
        update_hud(dt);
        return;
    }
    press_scripted(dt);
    if (paused_) return;
    if (input_.pressed(GameAction::Camera)) chase_->cycle_pov();
    if (input_.pressed(GameAction::Respot)) sim_->request_player_reset();
    chase_->set_look_back(input_.held(GameAction::LookBack));  // Ereignis 0x76 (0x431ad8), solange gehalten
    const bool back = ctx_.window.key_down(VK_BACK);
    if (back && !back_held_ && from_menu_) {
        // Rücktaste verlässt das Rennen: in der Karriere eine Niederlage.
        request(request_.career ? leave_career_race(ctx_) : menu_after_race(ctx_));
    }
    back_held_ = back;

    controls_ = input_.controls();
    const float game_dt = step_race(dt);
    const float car_impact = sim_->take_player_impact();
    if (car_impact > 0) chase_->notify_vehicle_impact(car_impact);  // 0x465d00
    clock_ += game_dt;
    if (!net_race_) log_events();

    chase_->update(camera_target(), game_dt);

    fx_cars_.clear();
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        fx::EffectsCar c;
        c.vehicle = sim_->car_visible(k) ? sim_->racer(k).vehicle.get() : nullptr;  // ausgeschieden: keine Effekte
        c.human = k == 0;
        c.brake = sim_->racer(k).last_controls.brake;
        fx_cars_.push_back(c);
    }
    if (const Traffic* traffic = sim_->traffic())
        for (size_t i = 0; i < traffic->size(); ++i) {
            const TrafficCar& t = traffic->car(i);
            fx::EffectsCar c;
            c.vehicle = traffic->visible(i) ? t.vehicle.get() : nullptr;
            c.brake = t.state == TrafficState::Hit || t.target < t.speed - 0.5f ? 1.0f : 0.0f;
            c.traffic = true;
            fx_cars_.push_back(c);
        }
    fx_->update(game_dt, fx_cars_, chase_->eye(), chase_->view());
    for (const BodyContact& c : sim_->take_body_contacts()) fx_->contact(c);

    fill_sound_input(sound_, *sim_, car_impact);
    const audio::EngineView view = chase_->pov() == kPovHood ? audio::EngineView::Hood : audio::EngineView::Outside;
    fill_engine_frame(engines_, *sim_, chase_->camera_view(), view);
    fill_sound_scene(sound_, *sim_, engines_, large_traffic_);
    ctx_.audio.race_frame(sound_, engines_, game_dt);
    sound_ = {};  // Ereignisfelder gelten nur für ein Bild

    if (sim_->race().racer(0).finished || sim_->race().state() == RaceState::Finished) {
        finished_for_ += dt;
        if (finished_for_ > kFinishLinger) {
            post_ = std::make_unique<PostRace>(ctx_, *hud_, *sim_, request_);
            ctx_.window.take_mouse();
        }
    }
    update_hud(dt);
    update_status(dt);
}

// One frame of the race with the input of the player. Returns its length in game time.
float RaceSession::step_race(float dt) {
    if (net_race_) return update_net_race(controls_, dt);
    // Zeitlupe der Sprung- und Crashkamera (0x42da40): die ganze Spielzeit läuft langsamer.
    const float game_dt = dt * chase_->time_scale();
    sim_->set_player_controls(controls_);
    sim_->update(game_dt, chase_->time_scale());
    return game_dt;
}

void RaceSession::update_status(float dt) {
    const Race& race = sim_->race();
    frame_seconds_ += dt;
    ++frames_;
    // Alle 5 s der Stand jedes Autos ins Log (Läufe ohne Bildschirm, -autodrive).
    log_timer_ -= dt;
    if (log_timer_ <= 0 && race.state() == RaceState::Running) {
        log_timer_ = 5.0f;
        log_line("Stand %s: Bildzeit %.1f ms über %d Bilder", frontend::format_result_time(race.race_time()).c_str(),
                 frames_ ? 1000.0f * frame_seconds_ / float(frames_) : 0.0f, frames_);
        frames_ = 0;
        frame_seconds_ = 0;
        for (size_t i = 0; i < sim_->racer_count(); ++i) {
            const Vehicle& v = *sim_->racer(i).vehicle;
            const RacerStatus& s = race.racer(i);
            log_line("Stand %s %s: (%.0f, %.0f, %.1f) %.0f km/h Gang %d, Runde %d, %.1f %%, Platz %d%s",
                     frontend::format_result_time(race.race_time()).c_str(), sim_->racer(i).car.c_str(), v.position().x,
                     v.position().y, v.position().z, v.speed() * 3.6f, v.gear(), s.display_lap(race.lap_target()),
                     s.percent, s.position, s.wrong_way ? ", falsch herum" : "");
        }
        if (const Traffic* traffic = sim_->traffic()) {
            int driving = 0, hit = 0;
            float nearest = 0;
            const Vehicle& me = *sim_->racer(0).vehicle;
            for (size_t i = 0; i < traffic->size(); ++i) {
                const TrafficCar& c = traffic->car(i);
                if (!traffic->visible(i)) continue;
                driving += c.state == TrafficState::Driving;
                hit += c.state == TrafficState::Hit;
                const Vec3 d = c.vehicle->position() - me.position();
                const float distance = std::sqrt(dot(d, d));
                if (nearest == 0 || distance < nearest) nearest = distance;
            }
            log_line("Stand %s Verkehr: %d fahren, %d getroffen, nächster %.0f m, %d Stöße, %d neu gesetzt",
                     frontend::format_result_time(race.race_time()).c_str(), driving, hit, nearest,
                     sim_->traffic_contacts(), traffic->teleports());
        }
    }
}

void RaceSession::draw_cars(GfxDevice* d3d, const CarScene& scene, CarPass pass) const {
    const bool reflected = pass == CarPass::Reflection;
    const bool without_own = pass == CarPass::Mirror || chase_->inside_car();
    for (size_t k = without_own ? 1 : 0; k < models_.size(); ++k) {
        if (!sim_->car_visible(k)) continue;
        CarPose pose = car_pose_of(*sim_->racer(k).vehicle);
        if (reflected) pose.body = reflected_placement_matrix(pose.body);
        models_[k]->draw(d3d, textures_, scene, pose);
    }
    draw_traffic(d3d, scene, reflected);
}

// Bildreihenfolge wie RenderFrame 0x40a580 und RenderFrameMain 0x409580 (Grafikstufe 3):
//   1. Cubemap der Autos (sechs Seiten, nur Welt, 0x40967c..0x40975d)
//   2. Szenenziel wählen (SceneRTSelect 0x40abd0)
//   3. City::draw: Straßenspiegelung (Ansicht 4, mit Autos), Welt der Spieleransicht, dann über den Rückruf
//      Geschwindigkeitsunschärfe 0x40cd40 und Autos, danach die Lampen-Flares
//   4. Partikel 0x404110 und Lichtschein der Autos 0x56d8d0
//   5. Szene in den Bildpuffer (0x40a6b6), danach Rennanzeige (Hud::RenderPass 0x409cd0)
namespace {

// Punkt 0.2 m außerhalb des Autos (Halbmaße 2.2 x 0.95 x 0.7 m) auf der Linie zum Auge.
Vec3 in_front_of(const Mat4& car, Vec3 eye) {
    const Vec3 center = {car.m[3][0], car.m[3][1], car.m[3][2] + 0.3f};
    const Vec3 to_eye = normalize(eye - center);
    constexpr float kHalfExtent[3] = {2.2f, 0.95f, 0.7f};
    float reach = 2.5f;
    for (int i = 0; i < 3; ++i) {
        const float along = std::fabs(dot(to_eye, Vec3{car.m[i][0], car.m[i][1], car.m[i][2]}));
        if (along * reach > kHalfExtent[i]) reach = kHalfExtent[i] / along;
    }
    return center + to_eye * (reach + 0.2f);
}

}  // namespace

void RaceSession::draw() {
    GfxDevice* d3d = ctx_.device.get();
    const float width = float(ctx_.device.width()), height = float(ctx_.device.height());

    CityView view;
    view.eye = chase_->eye();
    view.view = chase_->view();
    view.forward = view_forward(view.view);
    view.projection = chase_->projection(width, height);  // BuildProjection 0x40dd00
    view.viewport_width = width;
    view.flags = player_view_flags(reverse_);
    view.time = float(clock_);
    const Mat4 player = sim_->racer(0).vehicle->world_matrix();
    view.headlight_car = &player;

    CarScene scene;
    scene.view = view.view;
    scene.projection = view.projection;
    scene.lighting = CarLightingScene::InGame;
    scene.time = float(clock_);
    scene.ground = &sim_->collision();
    scene.lamps = &city_->light_tree();

    if (!environment_) {
        try {
            environment_ = std::make_unique<CarEnvironment>(d3d);
        } catch (const std::exception& e) {
            log_line("Rennen: keine Cubemap (%s), Autos ohne Spiegelung", e.what());
        }
    }
    if (environment_) {
        environment_->render(
            d3d, view.eye, view.view,
            [&](const Mat4& v, const Mat4& p, int) {
                CityView face = view;
                face.view = v;
                face.projection = p;
                face.forward = view_forward(v);
                face.viewport_width = float(environment_->edge());
                face.headlight_car = nullptr;
                face.options.road_reflection = 0;  // in die Seiten kommt nur die Welt, nie ein Auto
                face.options.headlights = 0;
                city_->draw(d3d, textures_, face);
            },
            clear_color());
        scene.environment = environment_.get();
    }

    const bool mirror = mirror_shown();
    if (mirror) draw_mirror(d3d, scene);

    fx_->begin_scene(clear_color());
    view.draw_reflected_cars = [&](GfxDevice* d) {
        CarScene mirror;  // only the camera: no environment map on the reflected cars
        mirror.view = scene.view;
        mirror.projection = scene.projection;
        mirror.shadow = false;
        mirror.lamps = scene.lamps;
        draw_cars(d, mirror, CarPass::Reflection);
    };
    view.draw_cars = [&](GfxDevice* d) {
        fx_->after_world();
        draw_cars(d, scene, CarPass::World);
    };
    view.cast_cars = [&](GfxDevice* d, const CastPlacer& place) { cast_cars(d, scene, place); };
    view.flare_layer = [&](const std::function<void()>& draw) { fx_->flare_layer(draw); };
    city_->draw(d3d, textures_, view);
    // Eigene Regel (#3993): Liegt die Sonderkamera hinter etwas, das nur das Bild kennt (Dächer, Requisiten), endet
    // sie, und das Bild wird mit der Verfolgerkamera neu gezeichnet. Geprüft wird ein Rechteck knapp vor dem Auto,
    // unter 60 Prozent sichtbar heißt verdeckt.
    if (chase_->special_mode() != 0 &&
        visible_share(d3d, view.view, view.projection, {in_front_of(player, view.eye), 1.2f, 0.7f}) < 0.6f) {
        fx_->end_scene();
        chase_->drop_jump();
        fx_->replace_view(chase_->eye(), chase_->view());
        // Ohne Unschärfe löscht niemand die Tiefe des verworfenen Bildes.
        d3d->clear(render::ClearPlanes::ColorDepth, clear_color());
        draw();  // ohne Sonderkamera, also ohne zweite Prüfung
        return;
    }
    fx_->draw_overlays(view.view, view.projection, width);
    fx_->end_scene();

    if (walls_) walls_->draw(d3d, {view.view, view.projection, chase_->eye(), 120.0f});
    const ScreenRect ui = ctx_.display.ui_rect(ctx_.device);
    if (mirror) mirror_.composite(d3d, ui);  // 0x409eff, before the HUD package
    if (!(paused_ && pause_->hides_hud())) hud_->draw(ui);
    if (paused_) {
        hud_->draw_package(pause_->player(), ui);
        if (const frontend::PackagePlayer* bar = pause_->bar()) hud_->draw_package(*bar, ui);
        if (const frontend::PackagePlayer* dialog = pause_->dialog()) hud_->draw_package(*dialog, ui);
    } else if (post_) {
        post_->draw_windows(*hud_, ui);
    }
    if (ctx_.window.own_pointer()) hud_->draw_pointer(pointer_, ui);
}

}  // namespace nfsu::app
