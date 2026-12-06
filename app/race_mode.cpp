#include "race_mode.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "core/log.h"
#include "career_store.h"
#include "display.h"
#include "frontend/feng_hash.h"
#include "game/career_race.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "platform/window.h"
#include "scene/world_effects.h"
#include "scene_util.h"

namespace nfsu::app {
namespace {

constexpr float kFinishLinger = 4.0f;  // Sekunden nach dem Ziel bis zum Ergebnis
constexpr double kAutoRaceLimit = 900;  // -autocareer: ein Rennen ohne Ziel wird nach dieser Rennzeit gewertet
const char* const kOpponentPaints[] = {"GLOSS_L1_COLOR01", "GLOSS_L1_COLOR03", "GLOSS_L1_COLOR07"};

CarAssembly assemble(const CarCatalog& catalog, const std::string& car, const std::string& paint, const std::string& rim,
                     const CarPreset* preset) {
    CarOptions o;
    if (!paint.empty()) o.paint = paint;
    o.rim = rim;
    if (preset) o.parts = preset->parts;
    try {
        return assemble_car(catalog, car, o);
    } catch (const std::exception& e) {
        log_line("Rennen: %s mit Lack '%s', Felge '%s' geht nicht (%s), nehme Serie", car.c_str(), paint.c_str(),
                 rim.c_str(), e.what());
        return assemble_car(catalog, car, CarOptions());
    }
}

std::string format_time(double s) {
    char buf[32];
    const int m = int(s / 60);
    std::snprintf(buf, sizeof(buf), "%d:%05.2f", m, s - m * 60);
    return buf;
}

int32_t ticks(double seconds) { return int32_t(seconds * hud::kTicksPerSecond); }

// Blickrichtung aus einer Ansichtsmatrix wie Mat4::look_at (Zeilenvektoren): dritte Spalte der Drehung.
Vec3 view_forward(const Mat4& v) { return normalize(Vec3{v.m[0][2], v.m[1][2], v.m[2][2]}); }

}  // namespace

RaceSession::RaceSession(Context& ctx, const ModeRequest& request)
    : ctx_(ctx), track_id_(std::atoi(request.track.c_str())), reverse_(request.reverse), from_menu_(request.from_menu),
      event_(request.event), request_(request),
      textures_(ctx.device.get()) {
    const Options& opt = ctx.options;
    IDirect3DDevice9* d3d = ctx.device.get();
    for (bool& k : keys_) k = true;
    ctx.window.set_escape_closes(false);

    const CarCatalog catalog(opt.data_dir);
    RaceSetup setup;
    const CareerRun* run = request.career && ctx.career ? ctx.career->run.get() : nullptr;
    if (run) {
        setup = career_race_setup(*run, request.levels);
    } else {
        setup.track_id = track_id_;
        setup.laps = opt.laps;
        setup.reverse = reverse_;
        setup.player_car = request.car;
        setup.opponent_cars = pick_opponents(catalog, request.car, opt.opponents);
        if (request.has_levels) {
            UpgradeSpec spec;
            spec.level = request.levels;
            setup.upgrades = spec;
        }
        setup.difficulty = opt.difficulty;
        // Rennart: Drag fährt eine Runde (0x434270), Drift und Drag schalten die Fahrphysik um.
        if (event_ == "drag") setup.mode = DriveMode::Drag, setup.laps = 1;
        if (event_ == "drift") setup.mode = DriveMode::Drift;
        // Lap Knock Out fährt auch im Schnellrennen immer 3 Runden (0x4b4e60).
        if (event_ == "knockout") setup.knockout = true, setup.laps = 3;
    }
    setup.autodrive = opt.autodrive;
    setup.test_pilot = opt.test_pilot;
    setup.tune = opt.tune;
    if (request.has_levels) {
        UpgradeSpec spec;
        spec.level = request.levels;
        setup.upgrades = spec;
    }
    setup.difficulty = request.difficulty >= 0 ? request.difficulty : opt.difficulty;
    // Rennart: Drag fährt eine Runde (0x434270), Drift und Drag schalten die Fahrphysik um.
    if (event_ == "drag") {
        setup.mode = DriveMode::Drag, setup.laps = 1;
        setup.career = request.career_event >= 0;
        // Prüfläufe mit festen Startplätzen, sonst jedes Mal neu gemischt.
        setup.seed = opt.fixed_dt > 0 || !opt.shot_path.empty() || opt.quit_after > 0 ? uint32_t(track_id_) : GetTickCount();
        input_.set_automatic(false);  // im Drag immer Handschaltung (0x4b56ac)
    }
    if (event_ == "drift") setup.mode = DriveMode::Drift;
    log_line("Rennen: Art %s, Schwierigkeit %d", event_.c_str(), setup.difficulty);
    sim_ = std::make_unique<RaceSimulation>(opt.data_dir, setup);

    city_ = std::make_unique<City>(d3d, textures_, opt.data_dir, track_id_);
    city_->keep_device_resources(true);  // release_device_resources() vor jedem Reset
    catalog.upload_textures(textures_);
    std::vector<std::vector<uint32_t>> car_solids;
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        const SimRacer& r = sim_->racer(k);
        const bool human = k == 0;
        const std::string paint = human && request.car == opt.car ? opt.paint : human ? "" : kOpponentPaints[(k - 1) % 3];
        // Karrieregegner tragen Lack und Anbauteile ihres Presets.
        const CarPreset* preset = run && !human && k < run->entrants().size()
                                      ? find_car_preset(ctx.career->presets, run->entrants()[k].preset)
                                      : nullptr;
        const CarAssembly assembly =
            assemble(catalog, r.car, paint, human && request.car == opt.car ? opt.rim : "", preset);
        models_.push_back(std::make_unique<CarModel>(d3d, textures_, assembly));
        std::vector<uint32_t> solids;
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
    for (size_t k = 0; k < sim_->racer_count(); ++k) fx_->add_car(k, sim_->racer(k).car, car_solids[k]);

    const Vehicle& player = *sim_->racer(0).vehicle;
    chase_ = std::make_unique<ChaseCamera>(player.info());
    chase_->set_ground(&sim_->collision());
    chase_->cut();
    chase_->update(chase_target_of(player), 0);

    hud::HudSettings hud_settings;
    hud_settings.drift = sim_->drift() != nullptr;
    hud_settings.drag = sim_->drag() != nullptr;
    hud_ = std::make_unique<hud::Hud>(d3d, opt.data_dir, track_id_, hud_settings);
    hud_->set_car(player.info().engine.max_rpm, player.info().engine.redline_rpm);
    countdown_begin_ = clock_;  // RaceSimulation startet den Countdown im Konstruktor

    input_.add_source(std::make_unique<KeyboardSource>(ctx.window));
    input_.add_source(std::make_unique<JoystickSource>(ctx.window.handle()));
    ctx.audio.start_race(track_id_ % 19, catalog.car(opt.car).index);
    SetWindowTextA(ctx.window.handle(), ("nfsu  |  " + sim_->track_info().name).c_str());
    log_line("Rennen: Strecke %d (%s), %d Runde(n)%s, %u Teilnehmer, Stadt %u Sektionen, %u Kollisionspolygone",
             track_id_, sim_->track_info().name.c_str(), sim_->race().lap_target(), reverse_ ? ", rückwärts" : "",
             unsigned(sim_->racer_count()), unsigned(city_->section_count()),
             unsigned(sim_->collision().data().polygons().size()));
}

RaceSession::~RaceSession() {
    ctx_.audio.stop_all();
    ctx_.window.set_escape_closes(true);
}

void RaceSession::release_device_resources() {
    environment_.reset();
    city_->release_device_resources();
    fx_->release_device_objects();
}

void RaceSession::log_events() {
    for (const RaceEvent& e : sim_->take_events()) {
        const char* who = e.racer >= 0 && size_t(e.racer) < sim_->racer_count() ? sim_->racer(size_t(e.racer)).car.c_str() : "-";
        switch (e.type) {
        case RaceEventType::Countdown: log_line("Rennen: Countdown %d", e.value); break;
        case RaceEventType::Go: log_line("Rennen: LOS"); break;
        case RaceEventType::Checkpoint: break;
        case RaceEventType::LapCompleted:
            log_line("Rennen: %s Runde %d in %s", who, e.value, format_time(e.time).c_str());
            break;
        case RaceEventType::Finished:
            log_line("Rennen: %s im Ziel, Platz %d, %s", who, e.value, format_time(e.time).c_str());
            break;
        case RaceEventType::KnockedOut:
            log_line("Rennen: %s ausgeschieden, Platz %d, %s", who, e.value, format_time(e.time).c_str());
            break;
        case RaceEventType::WrongWayOn: log_line("Rennen: %s Falschfahrt", who); break;
        case RaceEventType::WrongWayOff: log_line("Rennen: %s wieder richtig", who); break;
        case RaceEventType::Retired:
            log_line("Rennen: %s ausgeschieden, %s", who, e.value == kDragBlownEngine ? "Motorschaden" : "Totalschaden");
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

// Pausemenü wie Screen_MU_Pause_PC 0x4cd660 mit der Liste des Schnellrennens 0x4ce370: OptionName_1..4 =
// Resume Race (0xf6601088), Restart (0x80833fc2, 0x4cdb60), Options (0xb34993c9, 0x4cda80), Leave Race (0x2086fd56).
void RaceSession::pause() {
    paused_ = true;
    frontend::PackagePlayer* p = hud_->show_screen("MU_Pause_PC.fng");
    const uint32_t labels[4] = {0xf6601088, 0x80833fc2, 0xb34993c9, 0x2086fd56};
    for (int i = 0; i < 4; ++i) {
        const int o = p->package().find_object(frontend::feng_hash("OptionName_" + std::to_string(i + 1)));
        if (o >= 0) p->set_label(o, labels[i]);
    }
    p->set_focus(p->package().find_object(frontend::feng_hash("OptionName_1")));
    ctx_.audio.set_engine(0, 0);
    log_line("Rennen: Pause");
}

// Auswahl: Resume (0x4cdc40) setzt fort, Restart (0x4cdcf0) baut das Rennen neu, Leave Race (0x4cddb0) geht ins
// Menü. Options (0x4cdca0, MU_PauseOptions_PC.fng) fehlt noch. Escape setzt fort.
void RaceSession::update_pause() {
    frontend::PackagePlayer* p = hud_->screen();
    if (key_pressed(VK_UP)) p->move_focus(0, -1);
    if (key_pressed(VK_DOWN)) p->move_focus(0, 1);
    std::string choice;
    if (key_pressed(VK_RETURN) && p->focus() >= 0) choice = p->package().objects[size_t(p->focus())].name;
    if (key_pressed(VK_ESCAPE) || choice == "OptionName_1") {
        paused_ = false;
        hud_->show_screen("");
        log_line("Rennen: weiter");
    } else if (choice == "OptionName_2") {
        request(request_);
    } else if (choice == "OptionName_3") {
        log_line("Rennen: Optionen im Rennen fehlen noch");
    } else if (choice == "OptionName_4") {
        request(request_.career ? leave_career_race(ctx_) : ModeRequest{"menu", "", false, false});
    }
}

// Ergebnis nach dem Ziel in PostRaceResults.fng: je Platz Name, Auto, Zeit, Abstand zum Ersten und beste Runde.
// Punkte gibt es nur in der Karriere (ausgeblendet), leere Zeilen werden ausgeblendet. Enter oder Escape: Menü.
void RaceSession::show_results() {
    results_ = true;
    record_career(false);
    frontend::PackagePlayer* p = hud_->show_screen("PostRaceResults.fng");
    const Race& race = sim_->race();
    std::vector<size_t> order;
    for (size_t k = 0; k < sim_->racer_count(); ++k) order.push_back(k);
    std::sort(order.begin(), order.end(), [&](size_t a, size_t b) {
        const RacerStatus &ra = race.racer(a), &rb = race.racer(b);
        const int pa = ra.finished ? ra.finish_place : 100 + ra.position;
        const int pb = rb.finished ? rb.finish_place : 100 + rb.position;
        return pa < pb;
    });
    auto obj = [&](const std::string& name) { return p->package().find_object(frontend::feng_hash(name)); };
    auto text = [&](const std::string& name, const std::string& t) {
        const int o = obj(name);
        if (o >= 0) p->set_text(o, std::u16string(t.begin(), t.end()));
    };
    auto hide = [&](const std::string& name) {
        const int o = obj(name);
        if (o >= 0) p->set_visible(o, false);
    };
    const double winner = race.racer(order[0]).finished ? race.racer(order[0]).finish_time : 0;
    for (int row = 1; row <= 4; ++row) {
        const std::string n = std::to_string(row);
        hide("PointEarned_" + n);
        hide("TotalPoints_" + n);
        const size_t rows = sim_->drift() ? sim_->drift()->leaderboard().size() : order.size();
        if (size_t(row) > rows) {
            for (const char* f : {"Name", "Pos", "Time", "Lead"}) hide(f + n);
            for (const char* f : {"CarModel_", "BestLap_", "Position_", "RacerColor_", "CarColor_", "Back_", "Corner_"})
                hide(f + n);
            continue;
        }
        if (const DriftScoring* d = sim_->drift()) {
            // Driftrennen: Rangliste der Wertung, Punkte statt Zeit (Endplatz = Rang nach der letzten Runde).
            if (size_t(row) > d->leaderboard().size()) continue;
            const DriftScore& e = d->leaderboard()[size_t(row - 1)];
            text("Name" + n, e.name);
            text("CarModel_" + n, e.human ? sim_->racer(0).car : e.name);
            text("Pos" + n, n);
            text("Time" + n, std::to_string(int(e.points)));
            text("Lead" + n, "");
            text("BestLap_" + n, e.human && d->best() > 0 ? "Best " + std::to_string(int(d->best())) : "");
            continue;
        }
        const size_t k = order[size_t(row - 1)];
        const RacerStatus& r = race.racer(k);
        text("Name" + n, k == 0 ? "Player" : sim_->racer(k).car);
        text("CarModel_" + n, sim_->racer(k).car);
        text("Pos" + n, n);
        text("Time" + n, r.finished ? format_time(r.finish_time) : "--:--.--");
        text("Lead" + n, r.finished && row > 1 && winner > 0 ? "+" + format_time(r.finish_time - winner) : "");
        text("BestLap_" + n, r.best_lap > 0 ? format_time(r.best_lap) : "");
        if (r.retired) {  // Drag: Grund statt Zeit
            const int o = obj("Time" + n);
            if (o >= 0) p->set_label(o, r.retired == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel);
            text("Lead" + n, "");
        }
    }
    log_line("Rennen: Ergebnis");
}

// PostRaceStatsScreen::SetupDrag 0x49cc70: Zielzeit, Rückstand, Höchsttempo, perfekte Schaltungen und ihr Anteil.
// Links und rechts blättern durch die Fahrer.
void RaceSession::show_drag_stats(size_t racer) {
    stats_racer_ = int(racer);
    frontend::PackagePlayer* p = hud_->show_screen("PostRaceStats.fng");
    const frontend::FengPackage& pkg = p->package();
    auto obj = [&](const std::string& name) { return pkg.find_object(frontend::feng_hash(name)); };
    // Rundentabelle, Online-Block und unbenutzte Zeilen aus (Sichtbarkeit vererbt sich nicht).
    const int laps = obj("AllLapTimesGroup"), online = obj("ONLINE_REP_GROUP");
    for (size_t i = 0; i < pkg.objects.size(); ++i) {
        const int parent = pkg.objects[i].parent;
        if (int(i) == laps || int(i) == online || (parent >= 0 && (parent == laps || parent == online)) ||
            pkg.objects[i].name.rfind("LapNumber_", 0) == 0)
            p->set_visible(int(i), false);
    }
    for (int row = 6; row <= 9; ++row)
        for (const char* f : {"DataName_", "Data_"})
            if (const int o = obj(f + std::to_string(row)); o >= 0) p->set_visible(o, false);

    const Race& race = sim_->race();
    const RacerStatus& r = race.racer(racer);
    const DragCar& c = sim_->drag()->car(racer);
    double winner = 0;
    for (size_t k = 0; k < sim_->racer_count(); ++k)
        if (race.racer(k).finish_place == 1 && !race.racer(k).retired) winner = race.racer(k).finish_time;
    auto text = [&](const std::string& name, const std::string& t) {
        if (const int o = obj(name); o >= 0) p->set_text(o, std::u16string(t.begin(), t.end()));
    };
    auto label = [&](const std::string& name, uint32_t hash) {
        if (const int o = obj(name); o >= 0) p->set_label(o, hash);
    };
    const uint32_t titles[5] = {0xf9d7f4c2, 0xab44ed8b, 0x5d304669, 0x680ac597, 0x050b14e9};
    for (int i = 0; i < 5; ++i) label("DataName_" + std::to_string(i + 1), titles[i]);
    const bool home = r.finished && !r.retired;
    if (r.retired) label("Data_1", r.retired == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel);
    else text("Data_1", home ? format_time(r.finish_time) : "--:--.--");
    text("Data_2", home && winner > 0 && r.finish_place > 1 ? "+" + format_time(r.finish_time - winner) : "--");
    text("Data_3", std::to_string(int(c.top_speed * 3.6f)) + " KM/H");
    text("Data_4", std::to_string(c.perfect) + "/" + std::to_string(c.shifts));
    text("Data_5", std::to_string(c.shifts ? c.perfect * 100 / c.shifts : 0) + " %");
    text("RacerName", racer == 0 ? std::string("Player") : sim_->racer(racer).car);
    text("RaceFinishedPosition", r.finished ? std::to_string(r.finish_place) : "-");
    log_line("Rennen: %s %s, Höchsttempo %.0f km/h, %d von %d Schaltungen perfekt", sim_->racer(racer).car.c_str(),
             home ? format_time(r.finish_time).c_str() : "ohne Zeit", c.top_speed * 3.6f, c.perfect, c.shifts);
}

void RaceSession::update_results() {
    if (stats_racer_ >= 0) {
        const int n = int(sim_->racer_count());
        if (key_pressed(VK_LEFT)) show_drag_stats(size_t((stats_racer_ + n - 1) % n));
        if (key_pressed(VK_RIGHT)) show_drag_stats(size_t((stats_racer_ + 1) % n));
    }
    if (key_pressed(VK_RETURN) || key_pressed(VK_ESCAPE)) {
        if (sim_->drag() && stats_racer_ < 0) {
            show_drag_stats(0);
            return;
        }
        ModeRequest back{"menu", "", false, false};
        back.career_return = request_.career_event >= 0;
        request(back);
    }
}

// Karriere: Sieg = Erster (Race::DidPlayerWin 0x5a2f10, für M1 ohne Turnierpunkte: jede Etappe einzeln), beim
// Driften Erster der Wertung, beim Time-Trial-Ersatz im Ziel unter dem Zeitlimit. Aufgeben zählt als Niederlage
// (0x4abb50). Danach speichern wie der Autosave 0x4c96f0.
void RaceSession::record_career(bool leave) {
    if (career_recorded_ || request_.career_event < 0 || !ctx_.career || !ctx_.career->career) return;
    career_recorded_ = true;
    const RacerStatus& me = sim_->race().racer(0);
    bool won = !leave && me.finished && !me.retired && me.finish_place == 1;
    if (!leave && sim_->drift() && !sim_->drift()->leaderboard().empty()) won = sim_->drift()->leaderboard()[0].human;
    if (!leave && request_.time_limit > 0) won = me.finished && me.finish_time <= request_.time_limit;
    Career& c = *ctx_.career->career;
    const uint32_t id = uint32_t(request_.career_event);
    if (won) c.win_event(id, request_.difficulty < 0 ? c.difficulty() : request_.difficulty);
    else c.quit_event(id);
    log_line("Karriere: Event %u %s, Bargeld %.0f", id, won ? "gewonnen" : "verloren", c.cash());
    ctx_.career->save();
}

void RaceSession::update(float dt) {
    if (paused_ || post_) {
        if (paused_) update_pause();
        else update_results(dt);
        update_hud(dt);
        return;
    }
    if (key_pressed(VK_ESCAPE)) {
        pause();
        update_hud(dt);
        return;
    }
    input_.update();
    if (input_.pressed(GameAction::Camera)) chase_->cycle_pov();
    if (input_.pressed(GameAction::Respot)) sim_->request_player_reset();
    chase_->set_look_back(input_.held(GameAction::LookBack));  // Ereignis 0x76 (0x431ad8), solange gehalten
    const bool back = ctx_.window.key_down(VK_BACK);
    if (back && !back_held_ && from_menu_) {
        // Rücktaste verlässt das Rennen: in der Karriere eine Niederlage.
        request(request_.career ? leave_career_race(ctx_) : ModeRequest{"menu", "", false, false});
    }
    back_held_ = back;

    // Zeitlupe der Sprung- und Crashkamera (0x42da40): die ganze Spielzeit läuft langsamer.
    const float game_dt = dt * chase_->time_scale();
    controls_ = input_.controls();
    sim_->set_player_controls(controls_);
    sim_->update(game_dt);
    if (const float j = sim_->take_player_impact(); j > 0) chase_->notify_vehicle_impact(j);  // 0x465d00
    clock_ += game_dt;
    log_events();

    const Vehicle& player = *sim_->racer(0).vehicle;
    ChaseTarget target = chase_target_of(player);
    target.wrong_way = sim_->race().racer(0).wrong_way;
    chase_->update(target, game_dt);

    std::vector<fx::EffectsCar> fx_cars;
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        fx::EffectsCar c;
        c.vehicle = sim_->car_visible(k) ? sim_->racer(k).vehicle.get() : nullptr;  // ausgeschieden: keine Effekte
        c.human = k == 0;
        c.brake = sim_->racer(k).last_controls.brake;
        fx_cars.push_back(c);
    }
    fx_->update(game_dt, fx_cars, chase_->eye(), chase_->view());

    const EngineInfo& e = player.info().engine;
    const float throttle = sim_->drag() ? sim_->racer(0).last_controls.throttle
                           : sim_->racer(0).ai ? 0.7f : controls_.throttle;
    ctx_.audio.set_engine((player.rpm() - e.idle_rpm) / (std::max)(1.0f, e.max_rpm - e.idle_rpm), throttle);

    const bool given_up = ctx_.options.autocareer > 0 && sim_->race().race_time() > kAutoRaceLimit;
    if (sim_->race().racer(0).finished || sim_->race().state() == RaceState::Finished || given_up) {
        finished_for_ += dt;
        if (finished_for_ > kFinishLinger) post_ = std::make_unique<PostRace>(ctx_, *hud_, *sim_, request_);
    }
    update_hud(dt);
    update_status(dt);
}

// Füllt die Eingabe der Rennanzeige aus Fahrzeug, Rennen und Kamera (Felder und Quellen in hud/hud_state.h).
void RaceSession::update_hud(float dt) {
    const Race& race = sim_->race();
    const Vehicle& v = *sim_->racer(0).vehicle;
    const RacerStatus& me = race.racer(0);
    const EngineInfo& e = v.info().engine;
    if (race_begin_ == 0 && race.state() != RaceState::Grid && race.state() != RaceState::Countdown)
        race_begin_ = clock_ - race.race_time();

    hud::HudState s;
    s.rpm = v.rpm();
    s.idle_rpm = e.idle_rpm;
    s.redline_rpm = e.redline_rpm;
    s.max_rpm = e.max_rpm;
    s.speed = v.speed();
    s.gear = v.gear();
    s.shift_pending = v.shifting();
    s.shift_up_rpm = v.gear() >= 1 ? v.shift_up_rpm(v.gear()) : 0.0f;
    s.shift_class = v.performance_class();
    s.nitro_seconds = v.nitrous_total();  // car+0x3f0 = CarState+0x3b0
    s.shift_light_mode = !input_.automatic();  // Schaltlicht nur mit Schaltgetriebe (Spieler +0x23)

    s.laps_done = (std::max)(0, me.display_lap(race.lap_target()) - 1);
    s.laps_total = race.lap_target();
    s.open_route = race.config().open;
    s.clock_ticks = ticks(clock_);
    s.race_ticks = ticks(race.race_time());
    if (race_begin_ > 0) s.lap_start_ticks = ticks(race_begin_ + me.lap_start_time);
    s.best_lap_ticks = ticks(me.best_lap);
    s.last_lap_ticks = me.lap_times.empty() ? hud::kNoTime : ticks(me.lap_times.back());
    s.finished = me.finished;
    s.position = me.position;
    s.racers = int(race.racer_count());
    // Rennen +0x24 minus ausgeschiedene Fahrer (Zustand 3).
    for (size_t k = 0; k < race.racer_count(); ++k) s.racers -= race.racer(k).knocked_out ? 1 : 0;
    s.countdown_begin = ticks(countdown_begin_);
    s.race_begin = race_begin_ > 0 ? ticks(race_begin_) : hud::kNoTime;
    s.countdown_step = race.config().countdown_step;
    s.wrong_way = me.wrong_way;
    s.race_over = me.finished;
    s.racer_state = me.knocked_out ? 3 : 0;

    if (const DriftScoring* d = sim_->drift()) {
        s.drift = true;
        s.drift_multiplier = d->multiplier();
        s.drift_threshold = d->next_threshold();
        s.drift_current = int(d->current());
        s.drift_total = int(d->total());
        s.drift_banked = d->banked();
        s.drift_dropped = d->dropped();
        s.drift_losing = d->losing_multiplier();
        s.drift_too_slow = d->too_slow_to_gain();
        // DriftGauge 0x4a7b00: |Schräglauf| in Grad, 0 bei Rückwärtsfahrt, höchstens 90.
        s.drift_angle = v.forward_speed() < 0 ? 0.0f : (std::min)(90.0f, std::fabs(v.slip_angle()) * 57.29578f);
        for (const DriftScore& r : d->leaderboard()) s.board.push_back({r.name, int(r.points), r.human});
        s.position = d->player_place();
        s.racers = int(d->leaderboard().size());
    }
    if (const DragRace* d = sim_->drag()) {
        const DragCar& car = d->car(0);
        s.drag = true;
        s.engine_heat = v.engine_heat();
        s.shift_up_rpm = v.gear() >= 0 ? v.shift_up_rpm(v.gear()) : 0.0f;  // auch im Leerlauf (Anfahrdrehzahl)
        s.shift_window = v.shift_window();
        s.shift_message = car.message;
        s.shift_message_count = car.message_count;
        s.over_rev = v.shift_quality() < 0 && v.rpm() > e.redline_rpm;
        if (me.retired) s.race_over_label = me.retired == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel;
    }
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        if (!sim_->car_visible(k)) continue;
        const Vehicle& c = *sim_->racer(k).vehicle;
        s.cars.push_back({c.position().x, c.position().y, c.heading(), k == 0, k == 0});
    }
    const Vec3 look = chase_->look_target() - chase_->eye();
    s.camera_heading = std::atan2(look.y, look.x);
    // Startlinie (Rennen +0x554/+0x558): hier der erste Startplatz (vermutet nahe der Linie).
    const std::vector<StartPose> grid = race.grid(1);
    if (!grid.empty()) {
        s.has_start_line = true;
        s.start_x = grid[0].position.x;
        s.start_y = grid[0].position.y;
        s.start_heading = grid[0].heading;
    }
    // Ziellinie (Rennen +0x55c/+0x560) nur auf offenen Routen: hier das Ende der Route.
    if (race.config().open) {
        // Im Drag liegt das Ziel am Zielmarker, die Route läuft dahinter weiter.
        const float finish = sim_->drag() ? race.boundaries()[size_t(race.finish_index())] * 0.01f : 1.0f;
        const RouteSample end = race.route().at(race.route().length() * finish);
        s.has_finish_line = true;
        s.finish_x = end.point.x;
        s.finish_y = end.point.y;
        s.finish_heading = std::atan2(end.tangent.y, end.tangent.x);
    }
    hud_->update(s, dt);
}

void RaceSession::update_status(float dt) {
    const Race& race = sim_->race();
    frame_seconds_ += dt;
    ++frames_;
    // Alle 5 s der Stand jedes Autos ins Log (Läufe ohne Bildschirm, -autodrive).
    log_timer_ -= dt;
    if (log_timer_ <= 0 && race.state() == RaceState::Running) {
        log_timer_ = 5.0f;
        log_line("Stand %s: Bildzeit %.1f ms über %d Bilder", format_time(race.race_time()).c_str(),
                 frames_ ? 1000.0f * frame_seconds_ / float(frames_) : 0.0f, frames_);
        frames_ = 0;
        frame_seconds_ = 0;
        for (size_t i = 0; i < sim_->racer_count(); ++i) {
            const Vehicle& v = *sim_->racer(i).vehicle;
            const RacerStatus& s = race.racer(i);
            log_line("Stand %s %s: (%.0f, %.0f, %.1f) %.0f km/h Gang %d, Runde %d, %.1f %%, Platz %d%s",
                     format_time(race.race_time()).c_str(), sim_->racer(i).car.c_str(), v.position().x, v.position().y,
                     v.position().z, v.speed() * 3.6f, v.gear(), s.display_lap(race.lap_target()), s.percent, s.position,
                     s.wrong_way ? ", falsch herum" : "");
        }
    }
}

void RaceSession::draw_cars(IDirect3DDevice9* d3d, const CarScene& scene, bool reflected) const {
    for (size_t k = 0; k < models_.size(); ++k) {
        if (!sim_->car_visible(k)) continue;
        CarPose pose = car_pose_of(*sim_->racer(k).vehicle);
        if (reflected) pose.body = reflected_placement_matrix(pose.body);
        models_[k]->draw(d3d, textures_, scene, pose);
    }
}

// Bildreihenfolge wie RenderFrame 0x40a580 und RenderFrameMain 0x409580 (Grafikstufe 3):
//   1. Cubemap der Autos (sechs Seiten, nur Welt, 0x40967c..0x40975d)
//   2. Szenenziel wählen (SceneRTSelect 0x40abd0)
//   3. City::draw: Straßenspiegelung (Ansicht 4, mit Autos), Welt der Spieleransicht, dann über den Rückruf
//      Geschwindigkeitsunschärfe 0x40cd40 und Autos, danach die Lampen-Flares
//   4. Partikel 0x404110 und Lichtschein der Autos 0x56d8d0
//   5. Szene in den Bildpuffer (0x40a6b6), danach Rennanzeige (Hud::RenderPass 0x409cd0)
void RaceSession::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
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

    if (!environment_) {
        try {
            environment_ = std::make_unique<CarEnvironment>(d3d);
        } catch (const std::exception& e) {
            log_line("Rennen: keine Cubemap (%s), Autos ohne Spiegelung", e.what());
        }
    }
    if (environment_) {
        environment_->render(d3d, view.eye, view.view, [&](const Mat4& v, const Mat4& p, int) {
            setup_fixed_function(d3d);
            CityView face = view;
            face.view = v;
            face.projection = p;
            face.forward = view_forward(v);
            face.viewport_width = float(CarEnvironment::kEdge);
            face.headlight_car = nullptr;
            face.options.road_reflection = 0;  // in die Seiten kommt nur die Welt, nie ein Auto
            face.options.headlights = 0;
            city_->draw(d3d, textures_, face);
        }, clear_color());
        scene.environment = environment_.get();
        setup_fixed_function(d3d);
    }

    fx_->begin_scene(clear_color());
    view.draw_reflected_cars = [&](IDirect3DDevice9* d) {
        CarScene mirror = CarScene::from_device(d);
        mirror.shadow = false;
        draw_cars(d, mirror, true);
    };
    view.draw_cars = [&](IDirect3DDevice9* d) {
        fx_->after_world();
        draw_cars(d, scene, false);
    };
    city_->draw(d3d, textures_, view);
    fx_->draw_overlays(view.view, view.projection, width);
    fx_->end_scene();

    d3d->SetVertexShader(nullptr);
    d3d->SetPixelShader(nullptr);
    setup_fixed_function(d3d);
    if (walls_) {
        d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view.view));
        d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));
        walls_->draw(d3d, chase_->eye(), 120.0f);
    }
    hud_->draw(ctx_.display.ui_rect(ctx_.device));
}

}  // namespace nfsu::app
