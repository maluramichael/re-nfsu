#include "race_mode.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <stdexcept>

#include "autopilot/autopilot.h"
#include "career_store.h"
#include "config/settings.h"
#include "core/background.h"
#include "core/file.h"
#include "core/log.h"
#include "display.h"
#include "game/career_race.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "graphics_wiring.h"
#include "hit_sound_input.h"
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

CarAssembly assemble(const CarCatalog& catalog, const std::string& car, const CarOptions& options) {
    try {
        return assemble_car(catalog, car, options);
    } catch (const std::exception& e) {
        log_line("Rennen: %s mit Lack '%s', Felge '%s' geht nicht (%s), nehme Serie", car.c_str(),
                 options.paint.c_str(), options.rim.c_str(), e.what());
        return assemble_car(catalog, car, CarOptions{});
    }
}

// Two players with the same car and looks: the second one gets another colour to tell them apart. A paint among the
// parts would win over the colour, so it goes.
void repaint(std::string& paint, CarPartChoices& parts) {
    paint = kOpponentPaints[1];
    const auto is_paint = [](const auto& part) { return part.first == uint8_t(CarSlot::BasePaint); };
    parts.erase(std::remove_if(parts.begin(), parts.end(), is_paint), parts.end());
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
    for (View& v : views_) {
        v.input.set_automatic(!chosen.manual_transmission);
        v.input.set_shift_assist(chosen.shift_assist);
    }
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
    setup.street_props = opt.street_props.value_or(ctx.settings.street_props);
    // Zufall (Startplätze im Drag 0x4b4610, Verkehr): Prüfläufe starten fest. Der Wert kommt nicht aus der Uhr
    // (core/frame_clock.h ist die einzige Zeitquelle).
    static uint32_t races = 0;
    const bool repeatable = opt.fixed_dt > 0 || !opt.shot_path.empty() || opt.quit_after > 0;
    if (!ctx.net) setup.seed = repeatable ? uint32_t(track_id_) : GetCurrentProcessId() * 31u + ++races;
    if (setup.mode == DriveMode::Drag)
        for (View& v : views_) v.input.set_automatic(false);  // im Drag immer Handschaltung (0x4b56ac)
    std::optional<Crowd::Parts> people = load_start_people(setup);
    // Computer drivers, races between games and hidden or repeatable runs begin with a countdown of fixed length.
    const bool watched = !ctx.net && !computer_drives_ && !repeatable && !background_mode();
    const bool scene_asked = !ctx.net && !computer_drives_ && opt.start_scene.value_or(false);
    if (people && (watched || scene_asked)) setup.countdown_step = people->scene.countdown_step();
    sim_ = std::make_unique<RaceSimulation>(opt.data_dir, setup);
    players_ = sim_->humans();
    log_line("Rennen: Art %s, Schwierigkeit %d, Verkehrsstufe %d (%u Autos)", event_.c_str(), setup.difficulty,
             setup.traffic_level, sim_->traffic() ? unsigned(sim_->traffic()->size()) : 0u);

    city_ = std::make_unique<City>(d3d, textures_, opt.data_dir, track_id_);
    catalog.upload_textures(textures_);
    std::vector<std::vector<uint32_t>> car_solids;
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        const SimRacer& r = sim_->racer(k);
        const bool human = k < players_;
        const bool first = k == 0;
        const SecondPlayer* second = human && !first && request.second ? &*request.second : nullptr;
        const netrace::CarDescription* net_car = ctx.net ? &ctx.net->car_of_racer(k) : nullptr;
        std::string paint = net_car                           ? net_car->paint
                            : first && request.car == opt.car ? opt.paint
                            : human                           ? ""
                                                              : kOpponentPaints[(k - 1) % 3];
        const std::string rim = net_car ? net_car->rim : first && request.car == opt.car ? opt.rim : "";
        // Karrieregegner tragen Lack und Anbauteile ihres Presets.
        const CarPreset* preset = run && !human && k < run->entrants().size()
                                      ? find_car_preset(ctx.career->presets, run->entrants()[k].preset)
                                      : nullptr;
        CarPartChoices parts = net_car  ? net_car->parts
                               : first  ? request.car_parts
                               : second ? second->car_parts
                               : preset ? preset->parts
                                        : CarPartChoices();
        if (second && r.car == sim_->racer(0).car && parts == request.car_parts) repaint(paint, parts);
        // Upgraded discs come with the brake upgrade of a player's car; the AI wears the part of its preset.
        const int brake_level = human || net_car ? r.upgrades.level[size_t(kBrakePath)] : 0;
        CarOptions car_options;
        if (!paint.empty()) car_options.paint = paint;
        car_options.rim = rim;
        car_options.parts = parts;  // preset of the opponent or look from the garage
        car_options.brake_level = brake_level;
        car_options.lod = car_detail_lod(ctx_.settings.graphics);
        racer_options_.push_back(car_options);
        const CarAssembly assembly = assemble(catalog, r.car, car_options);
        if (first && !parts.empty())
            log_line("Rennen: Spielerauto mit %u Optikteilen aus der Garage", unsigned(parts.size()));
        models_.push_back(std::make_unique<CarModel>(d3d, textures_, assembly));
        if (sim_->drag()) damage_.emplace_back(assembly.breakable);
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
    fx::EffectsOptions effects = effects_options(ctx_.settings.graphics);
    // Split screen runs without motion blur and light trails. The enhanced look keeps its post target per view
    // because it needs the target for smooth edges and glow even when both switches are off.
    if (split()) effects.motion_blur = effects.light_streaks = false;
    effects.split_screen = split();
    for (size_t p = 0; p < players_; ++p) {
        views_[p].fx = std::make_unique<fx::RaceEffects>(d3d, opt.data_dir, effects);
        views_[p].fx->load_world_emitters(track_id_);
        for (size_t k = 0; k < sim_->racer_count(); ++k) views_[p].fx->add_car(k, sim_->racer(k).car, car_solids[k]);
    }
    car_lod_ = car_detail_lod(ctx_.settings.graphics);
    load_traffic(d3d);
    seed_ = setup.seed;
    const bool with_scene = !ctx.net && opt.start_scene.value_or(ctx.settings.start_scene && watched);
    if (people) place_start_crowd(std::move(*people), setup, with_scene);

    for (size_t p = 0; p < players_; ++p) {
        View& view = views_[p];
        const Vehicle& car = *sim_->racer(p).vehicle;
        view.chase = std::make_unique<ChaseCamera>(car.info());
        view.chase->set_ground(&sim_->collision());
        view.chase->set_jump_road([this, p](Vec3 position, float speed) {
            if (jump_camera_blocked(track_id_, position)) return std::vector<RoadStep>{};
            const int line = sim_->racer(p).vehicle->performance_class();
            return road_preview(sim_->roads(), sim_->race().route(), {line, position, speed});
        });
        view.chase->set_noise(sim_->drag() != nullptr);
        // No jump and crash cameras in split screen: their slow motion would slow the other player too (own rule).
        view.chase->set_jump_camera_level(split() ? 0 : chosen.jump_camera);
        choose_camera(p, chosen);

        hud::HudSettings hud_settings;
        hud_settings.drift = sim_->drift() != nullptr;
        hud_settings.drag = sim_->drag() != nullptr;
        hud_settings.time_style = ctx_.language.time_style;
        hud_settings.split_player = split() ? int(p) + 1 : 0;
        hud::apply_hud_options(chosen, hud_settings);
        view.hud = std::make_unique<hud::Hud>(d3d, opt.data_dir, track_id_, hud_settings, ctx_.language.name);
        view.hud->set_car(car.info().engine.max_rpm, car.info().engine.redline_rpm);
    }
    if (ctx.net)
        start_net_race();
    else if (!scene_)
        countdown_begin_ = clock_;  // RaceSimulation starts the countdown in its constructor

    constexpr uint32_t kSeedStep = 0x9e3779b9;  // far apart, neighbouring seeds begin alike
    for (size_t k = players_; !ctx.net && k < sim_->racer_count(); ++k)
        start_revs_.emplace_back(setup.seed + uint32_t(k) * kSeedStep);

    add_input_sources();
    const UpgradeSpec parts = setup.upgrades ? *setup.upgrades : UpgradeSpec::all(setup.tune);
    RaceSoundSetup sounds;
    sounds.car = {catalog.car(sim_->racer(0).car).index,
                  parts.level[2],
                  parts.level[4],
                  parts.level[7],
                  setup.mode == DriveMode::Drift,
                  parts.level[3],
                  audio::fitted_turbo_brand(parts.level[3], request.turbo_brand)};
    if (setup.mode == DriveMode::Drift) sounds.mix = audio::MixState::Drift;
    if (setup.mode == DriveMode::Drag) sounds.mix = audio::MixState::Drag;
    sounds.player = player_sound_car(*sim_, catalog.cars());
    sounds.engines = engine_cars(*sim_, catalog.cars());
    sounds.special_streams = sim_->drag() || sim_->train() || plane_heard(*sim_);
    sounds.ambience = audio::ambience_track(track_id_, city_->stream(), sim_->track().zones);
    using Direction = SoundSphere::Direction;
    sounds.spheres = sound_spheres(sim_->track(), reverse_ ? Direction::Backwards : Direction::Forwards);
    ctx.audio.start_race(sounds);
    large_traffic_ = large_traffic(*sim_, catalog.cars());
    ctx.window.set_title("nfsu  |  " + sim_->track_info().name);
    log_line("Rennen: Strecke %d (%s), %d Runde(n)%s, %u Teilnehmer, Stadt %u Sektionen, %u Kollisionspolygone",
             track_id_, sim_->track_info().name.c_str(), sim_->race().lap_target(), reverse_ ? ", rückwärts" : "",
             unsigned(sim_->racer_count()), unsigned(city_->section_count()),
             unsigned(sim_->collision().data().polygons().size()));
}

void RaceSession::sync_car_lod() {
    const int lod = car_detail_lod(ctx_.settings.graphics);
    if (lod == car_lod_ || !catalog_ || models_.size() != racer_options_.size()) return;
    GfxDevice* d3d = ctx_.device.get();
    for (size_t k = 0; k < models_.size(); ++k) {
        CarOptions options = racer_options_[k];
        options.lod = lod;
        const CarAssembly assembly = assemble(*catalog_, sim_->racer(k).car, options);
        models_[k] = std::make_unique<CarModel>(d3d, textures_, assembly);
        if (k < damage_.size()) models_[k]->set_damage(damage_[k].shown());
        std::vector<uint32_t> solids;
        solids.reserve(assembly.pieces.size());
        for (const CarPiece& piece : assembly.pieces) solids.push_back(assembly.solids[piece.solid].hash);
        for (size_t p = 0; p < players_; ++p) views_[p].fx->add_car(k, sim_->racer(k).car, solids);
    }
    load_traffic(d3d);
    car_lod_ = lod;
    log_line("Race: car geometry detail changed to LOD %d", lod);
}

// Models of all traffic kinds in all paints up front (a car that is placed again changes its paint, 0x59b5d0), and the
// lights of each traffic car behind those of the race cars.
void RaceSession::load_traffic(GfxDevice* d3d) {
    const Traffic* traffic = sim_->traffic();
    if (!traffic) return;
    traffic_models_ =
        std::make_unique<TrafficModels>(d3d, textures_, *catalog_, car_detail_lod(ctx_.settings.graphics));
    for (size_t i = 0; i < traffic->size(); ++i) {
        const TrafficKind& kind = traffic->kinds()[size_t(traffic->car(i).kind)];
        for (const uint8_t paint : kind.paints) traffic_models_->model(kind.car, paint);
        for (size_t p = 0; p < players_; ++p)
            views_[p].fx->add_car(sim_->racer_count() + i, kind.car,
                                  traffic_models_->solids(kind.car, traffic->car(i).paint));
    }
    log_line("Rennen: Verkehr mit %u Modellen", unsigned(traffic_models_->model_count()));
}

std::vector<TrafficInstance> RaceSession::visible_traffic(const CarScene& scene) const {
    const Traffic* traffic = sim_->traffic();
    if (!traffic || !traffic_models_ || scene_) return {};  // 0x59b710: no traffic in the scenes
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
void RaceSession::cast_cars(GfxDevice* d3d, const CarScene& scene, const CastPlacer& place, size_t player) const {
    for (size_t k = 0; k < models_.size(); ++k)
        if (k != player && car_shown(k)) models_[k]->draw_shape(d3d, shown_pose(k), place);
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
                if (e.racer >= 0 && size_t(e.racer) < damage_.size()) damage_[size_t(e.racer)].repair();
                if (e.racer >= 0 && size_t(e.racer) < players_) {
                    views_[size_t(e.racer)].chase->cut();
                    views_[size_t(e.racer)].fx->camera_cut();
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
    const GameOptions& o = ctx_.settings.options;
    const ControlBindings* bindings[2] = {&o.bindings, &o.second_bindings};
    // Split screen: player 2 has the second controller. With only one connected it is theirs, player 1 has the
    // keyboard.
    int pads[2] = {0, -1};
    if (split()) {
        std::array<std::vector<KeyBinding>, 2> keys = split_screen_keys(o.bindings, o.second_bindings);
        for (size_t p = 0; p < 2; ++p)
            views_[p].input.add_source(std::make_unique<KeyboardSource>(ctx_.window, std::move(keys[p])));
        const bool two = !ctx_.pad && Joystick(ctx_.window.handle(), 1).connected();
        pads[0] = two ? 0 : -1;
        pads[1] = two ? 1 : 0;
    } else {
        views_[0].input.add_source(std::make_unique<KeyboardSource>(ctx_.window, keyboard_bindings(o.bindings)));
    }
    // Mit Autopilot kommt statt eines echten Geräts sein Gamepad dazu.
    if (ctx_.pad) {
        views_[0].input.add_source(std::make_unique<PadSource>(*ctx_.pad));
        return;
    }
    for (size_t p = 0; p < players_; ++p)
        if (pads[p] >= 0)
            views_[p].input.add_source(std::make_unique<JoystickSource>(ctx_.window.handle(), *bindings[p], pads[p]));
}

void RaceSession::observe(autopilot::Scene& scene) const {
    scene.race = sim_.get();
    scene.jump_camera = views_[0].chase && views_[0].chase->special_mode() != 0;
    scene.pause = paused_ ? pause_.get() : nullptr;
    scene.results = post_ ? post_->flow() : nullptr;
}

// Pausemenü und OPTIONS im Rennen führt frontend/pause_menu; hier Tasten, Ton, Wirkung und Moduswechsel.
void RaceSession::pause() {
    paused_ = true;
    if (!pause_)
        pause_ = std::make_unique<frontend::PauseMenu>(frontend::PauseMenu::load_packages(ctx_.options.data_dir),
                                                       views_[0].hud->language(), ctx_.settings,
                                                       frontend::paused_race(*sim_));
    pause_->open();
    const CareerRun* career = request_.career && ctx_.career ? ctx_.career->run.get() : nullptr;
    pause_->set_leave_cost(career                           ? frontend::leave_cost(*career)
                           : request_.series                ? frontend::LeaveCost::Series
                           : sim_->race().config().free_run ? frontend::LeaveCost::Nothing
                                                            : frontend::LeaveCost::Loss);
    pause_->set_mirror_row(!split() && !is_chase_pov(views_[0].chase->pov()));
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
    bool pause_key = false;
    for (size_t p = 0; p < players_; ++p) {
        views_[p].input.update();
        pause_key = pause_key || views_[p].input.pressed(GameAction::Pause);
    }
    if (menu_input_.escaped() || (!used && pause_key)) pause_->escape();
    press_scripted(dt);
    pointer_ = frontend::menu_pointer(ctx_.window.take_mouse(), ctx_.display.ui_rect(ctx_.device));
    pause_->point(pointer_, &views_[0].hud->fonts());
    pause_->update(dt * 1000.0f);
    for (const MenuSound s : pause_->take_sounds()) ctx_.audio.menu_sound(s);
    apply_options(pause_->take_effects());
    const frontend::OptionsChanges changes = pause_->take_changes();
    if (changes.display) ctx_.display.request(ctx_.settings.display);  // Display, Customize
    if (changes.live_display) ctx_.display.request_live(ctx_.settings.display);
    if (changes.save) {
        save_options(ctx_);
        ctx_.display.save_graphics(ctx_.settings.graphics);
    }
    sync_car_lod();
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

ChaseTarget RaceSession::camera_target(size_t player) const {
    const RacerStatus& racer = sim_->race().racer(player);
    ChaseTarget target = chase_target_of(*sim_->racer(player).vehicle);
    target.wrong_way = racer.wrong_way;
    target.route_distance = racer.sample.distance;
    return target;
}

void RaceSession::choose_camera(size_t player, const GameOptions& o) {
    ChaseCamera& chase = *views_[player].chase;
    chase.set_pov(o.drive_camera);
    std::optional<DragCamera> cameras;
    if (sim_->drag() && o.drag_cameras) {
        const std::string trackb = "Tracks/TRACKB" + std::to_string(track_id_) + ".lzc";
        std::vector<DragCameraKey> keys =
            load_drag_camera_keys(ChunkFile::load(path_join(ctx_.options.data_dir, trackb)));
        if (!keys.empty()) cameras.emplace(std::move(keys), sim_->race().route().length());
    }
    chase.set_drag_camera(std::move(cameras));
    chase.cut();
    chase.update(camera_target(player), 0);
}

// The part of apply_options that each player has of their own.
void RaceSession::apply_view_options(size_t player, const frontend::RaceOptionEffects& changed) {
    const GameOptions& o = ctx_.settings.options;
    View& view = views_[player];
    if (changed.jump_camera && !split()) view.chase->set_jump_camera_level(o.jump_camera);
    if (changed.camera) {
        choose_camera(player, o);  // show the new view behind the menu already
        pause_->set_mirror_row(!split() && !is_chase_pov(view.chase->pov()));
        view.fx->camera_cut();  // new camera position: no speed-blur spike from the old eye
    }
    if (changed.bindings) view.input.clear_sources();
    if (changed.transmission) {
        view.input.set_automatic(!o.manual_transmission && !sim_->drag());
        view.input.set_shift_assist(o.shift_assist);
    }
    if (changed.hud) view.hud->set_options(o);
}

// Im Pausemenü geänderte Einstellungen sofort übernehmen.
void RaceSession::apply_options(const frontend::RaceOptionEffects& changed) {
    if (!changed.any()) return;
    const GameOptions& o = ctx_.settings.options;
    if (changed.volumes) ctx_.audio.set_volumes(o);
    for (size_t p = 0; p < players_; ++p) apply_view_options(p, changed);
    if (changed.damage) update_damage();  // 0x4bedb0 redraws the cars behind the menu
    if (changed.stability_control) sim_->set_stability_control(o.stability_control || computer_drives_);
    if (changed.bindings) {
        add_input_sources();
        for (size_t p = 0; p < players_; ++p) views_[p].input.update();  // noch gehaltene Tasten gelten nicht als neu
    }
}

// -keys in the race: "pause" pauses (like Escape), "accept" skips the start scene, the other menu keys go to the
// pause menu.
void RaceSession::press_scripted(float dt) {
    if (ctx_.menu_keys.empty()) return;
    key_timer_ -= dt;
    if (key_timer_ > 0) return;
    const std::string k = ctx_.menu_keys.front();
    const bool skip = scene_ && !paused_ && k == "accept";
    if (!paused_ && !skip && k != "pause") return;
    key_timer_ = kScriptKeyPause;
    ctx_.menu_keys.erase(ctx_.menu_keys.begin());
    log_line("Rennen: Eingabe %s", k.c_str());
    frontend::MenuKey key;
    if (skip) {
        end_start_scene();
    } else if (k == "pause") {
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
    frontend::ResultsKeys keys = post_->point(pointer_, &views_[0].hud->fonts());
    keys.up |= key_pressed(VK_UP);
    keys.down |= key_pressed(VK_DOWN);
    keys.left |= key_pressed(VK_LEFT);
    keys.right |= key_pressed(VK_RIGHT);
    keys.accept |= key_pressed(VK_RETURN);
    keys.back |= key_pressed(VK_ESCAPE);
    if (keys.up) ctx_.audio.menu_sound(MenuSound::Up);
    if (keys.down) ctx_.audio.menu_sound(MenuSound::Down);
    if (keys.left) ctx_.audio.menu_sound(MenuSound::Left);
    if (keys.right) ctx_.audio.menu_sound(MenuSound::Right);
    if (keys.accept) ctx_.audio.menu_sound(MenuSound::Select);
    if (keys.back) ctx_.audio.menu_sound(MenuSound::Back);
    if (auto next = post_->update(keys, dt)) request(*next);
}

void RaceSession::update(float dt) {
    if (paused_ || post_) {
        if (paused_)
            update_pause(dt);
        else
            update_results(dt);
        if (post_ && scene_) play_scene(dt);
        if (net_race_) clock_ += update_net_race({}, dt);
        if (paused_) {
            audio::RaceSoundInput silent;
            silent.paused = true;  // the sounds of the race are silent, the music goes on
            audio::EngineFrame engines;
            engines.paused = true;
            ctx_.audio.race_frame(silent, engines, dt);
        } else {
            play_end_sounds(dt);
        }
        update_feedback(dt);
        update_hud(dt);
        return;
    }
    bool pause_key = false;
    for (size_t p = 0; p < players_; ++p) {
        views_[p].input.update();
        pause_key = pause_key || views_[p].input.pressed(GameAction::Pause);
    }
    // Escape always pauses, also when the pause is bound to another key. In the start scene the pause key skips, as
    // Start on the pad does in the original.
    if (key_pressed(VK_ESCAPE) || (pause_key && !scene_)) {
        pause();
        update_feedback(dt);
        update_hud(dt);
        return;
    }
    press_scripted(dt);
    if (paused_) return;
    if (scene_) {
        const bool enter = key_pressed(VK_RETURN), space = key_pressed(VK_SPACE);
        if (enter || space || pause_key) end_start_scene();
    }
    if (scene_) {
        update_start_scene(dt);
        return;
    }
    for (size_t p = 0; p < players_; ++p) {
        const View& view = views_[p];
        if (view.input.pressed(GameAction::Camera)) view.chase->cycle_pov();
        if (view.input.pressed(GameAction::Respot)) sim_->request_player_reset(p);
        view.chase->set_look_back(view.input.held(GameAction::LookBack));  // Ereignis 0x76 (0x431ad8), solange gehalten
    }
    const bool back = ctx_.window.key_down(VK_BACK);
    if (back && !back_held_ && from_menu_) {
        // Rücktaste verlässt das Rennen: in der Karriere eine Niederlage.
        request(request_.career ? leave_career_race(ctx_) : menu_after_race(ctx_));
    }
    back_held_ = back;

    for (size_t p = 0; p < players_; ++p) views_[p].controls = views_[p].input.controls();
    const float game_dt = step_race(dt);
    update_feedback(game_dt);
    for (size_t p = 0; p < players_; ++p) {
        const float impact = sim_->take_player_impact(p);
        if (impact > 0) views_[p].chase->notify_vehicle_impact(impact);  // 0x465d00
    }
    clock_ += game_dt;
    update_crowd();
    if (!net_race_) log_events();

    for (size_t p = 0; p < players_; ++p) views_[p].chase->update(camera_target(p), game_dt);

    collect_fx_cars();
    const std::vector<BodyContact> contacts = sim_->take_body_contacts();
    for (size_t p = 0; p < players_; ++p) {
        views_[p].fx->update(game_dt, fx_cars_, views_[p].chase->eye(), views_[p].chase->view());
        for (const BodyContact& c : contacts)
            if (!c.road) views_[p].fx->contact(c);  // the sparks on the road are not rebuilt yet
    }
    update_damage();

    play_sounds(contacts, game_dt);

    // Split screen waits for both players.
    const bool over = sim_->race().state() == RaceState::Finished || (!split() && sim_->race().racer(0).finished);
    if (over) {
        finished_for_ += dt;
        if (finished_for_ > kFinishLinger) {
            post_ = std::make_unique<PostRace>(ctx_, *views_[0].hud, *sim_, request_);
            ctx_.window.take_mouse();
            begin_end_scene();
        }
    }
    update_hud(dt);
    update_status(dt);
}

void RaceSession::collect_fx_cars() {
    fx_cars_.clear();
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        fx::EffectsCar c;
        c.vehicle = car_shown(k) ? &shown_vehicle(k) : nullptr;  // knocked out: no effects
        c.human = k < players_;
        c.brake = sim_->racer(k).last_controls.brake;
        if (k < damage_.size() && ctx_.settings.options.drag_dark_lamps) c.broken = broken_lamps(damage_[k].shown());
        fx_cars_.push_back(c);
    }
    if (const Traffic* traffic = sim_->traffic())
        for (size_t i = 0; i < traffic->size(); ++i) {
            const TrafficCar& t = traffic->car(i);
            fx::EffectsCar c;
            c.vehicle = traffic->visible(i) && !scene_ ? t.vehicle.get() : nullptr;
            c.brake = t.state == TrafficState::Hit || t.target < t.speed - 0.5f ? 1.0f : 0.0f;
            c.traffic = true;
            fx_cars_.push_back(c);
        }
}

void RaceSession::play_sounds(const std::vector<BodyContact>& contacts, float dt) {
    fill_sound_input(sound_, *sim_);
    fill_world_hits(sound_, *sim_, contacts);
    const audio::EngineView view =
        !scene_ && views_[0].chase->pov() == kPovHood ? audio::EngineView::Hood : audio::EngineView::Outside;
    fill_engine_frame(engines_, *sim_, scene_ ? scene_->camera() : views_[0].chase->camera_view(), view);
    for (size_t k = 0; k < scene_cars_.size(); ++k) {
        engines_.cars[k].position = shown_vehicle(k).position();
        engines_.cars[k].forward = shown_vehicle(k).forward();
    }
    rev_engines(dt);
    fill_sound_scene(sound_, *sim_, engines_, large_traffic_);
    if (!split()) fill_tunnel(sound_, engines_, sim_->track().zones);  // no tunnel sounds with two players (0x52b2d0)
    sound_.special_camera = views_[0].chase->special_mode() != 0;
    ctx_.audio.race_frame(sound_, engines_, dt);
    sound_ = {};  // the events count for one frame only
}

// One frame of the race with the input of the player. Returns its length in game time.
float RaceSession::step_race(float dt) {
    if (net_race_) return update_net_race(views_[0].controls, dt);
    // Zeitlupe der Sprung- und Crashkamera (0x42da40): die ganze Spielzeit läuft langsamer.
    const float game_dt = dt * views_[0].chase->time_scale();
    for (size_t p = 0; p < players_; ++p) sim_->set_player_controls(views_[p].controls, p);
    sim_->update(game_dt, views_[0].chase->time_scale());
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
        log_line("Race: state %08x", sim_->state_hash());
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

}  // namespace nfsu::app
