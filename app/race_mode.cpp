#include "race_mode.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include "core/log.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "platform/window.h"
#include "scene_util.h"

namespace nfsu::app {
namespace {

constexpr float kFinishLinger = 6.0f;  // Sekunden nach dem Ziel, bis es zurück ins Menü geht
const char* const kOpponentPaints[] = {"GLOSS_L1_COLOR01", "GLOSS_L1_COLOR03", "GLOSS_L1_COLOR07"};

CarAssembly assemble(const CarCatalog& catalog, const std::string& car, const std::string& paint, const std::string& rim) {
    CarOptions o;
    if (!paint.empty()) o.paint = paint;
    o.rim = rim;
    try {
        return assemble_car(catalog, car, o);
    } catch (const std::exception& e) {
        log_line("Rennen: %s mit Lack '%s', Felge '%s' geht nicht (%s), nehme Serie", car.c_str(), paint.c_str(),
                 rim.c_str(), e.what());
        return assemble_car(catalog, car, CarOptions());
    }
}

// Gegner aus den Tuner-Autos der Teile-Datenbank: jedes dritte, damit das Feld gemischt ist.
std::vector<std::string> pick_opponents(const CarCatalog& catalog, const std::string& player, int count) {
    std::vector<std::string> out;
    for (int pass = 0; pass < 2; ++pass)
        for (const CarTypeInfo& c : catalog.cars()) {
            if (int(out.size()) >= count) return out;
            if (c.is_traffic() || c.name == player || std::find(out.begin(), out.end(), c.name) != out.end()) continue;
            if (pass == 0 && c.index % 3 != 1) continue;
            out.push_back(c.name);
        }
    return out;
}

std::string format_time(double s) {
    char buf[32];
    const int m = int(s / 60);
    std::snprintf(buf, sizeof(buf), "%d:%05.2f", m, s - m * 60);
    return buf;
}

}  // namespace

RaceSession::RaceSession(Context& ctx, const std::string& track, bool reverse, bool from_menu)
    : ctx_(ctx), track_id_(std::atoi(track.c_str())), reverse_(reverse), from_menu_(from_menu),
      textures_(ctx.device.get()) {
    const Options& opt = ctx.options;
    IDirect3DDevice9* d3d = ctx.device.get();

    const CarCatalog catalog(opt.data_dir);
    RaceSetup setup;
    setup.track_id = track_id_;
    setup.laps = opt.laps;
    setup.reverse = reverse_;
    setup.player_car = opt.car;
    setup.opponent_cars = pick_opponents(catalog, opt.car, opt.opponents);
    setup.autodrive = opt.autodrive;
    sim_ = std::make_unique<RaceSimulation>(opt.data_dir, setup);

    city_ = std::make_unique<City>(d3d, textures_, opt.data_dir, track_id_);
    catalog.upload_textures(textures_);
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        const SimRacer& r = sim_->racer(k);
        const bool human = k == 0;
        const std::string paint = human ? opt.paint : kOpponentPaints[(k - 1) % 3];
        models_.push_back(std::make_unique<CarModel>(d3d, textures_, assemble(catalog, r.car, paint, human ? opt.rim : "")));
        const Vec3 p = r.vehicle->position();
        log_line("Rennen: Platz %u %s bei (%.1f, %.1f, %.1f)%s", unsigned(k), r.car.c_str(), p.x, p.y, p.z,
                 r.ai ? " (KI)" : "");
    }
    if (opt.walls) walls_ = std::make_unique<WallOverlay>(sim_->collision());

    const Vehicle& player = *sim_->racer(0).vehicle;
    chase_ = std::make_unique<ChaseCamera>(player.info());
    chase_->set_ground(&sim_->collision());
    chase_->cut();
    chase_->update(chase_target_of(player), 0);

    input_.add_source(std::make_unique<KeyboardSource>(ctx.window));
    ctx.audio.start_race(track_id_ % 19, catalog.car(opt.car).index);
    log_line("Rennen: Strecke %d (%s), %d Runde(n)%s, %u Teilnehmer, Stadt %u Sektionen, %u Kollisionspolygone",
             track_id_, sim_->track_info().name.c_str(), sim_->race().lap_target(), reverse_ ? ", rückwärts" : "",
             unsigned(sim_->racer_count()), unsigned(city_->section_count()),
             unsigned(sim_->collision().data().polygons().size()));
}

RaceSession::~RaceSession() { ctx_.audio.stop_all(); }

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
        case RaceEventType::WrongWayOn: log_line("Rennen: %s Falschfahrt", who); break;
        case RaceEventType::WrongWayOff: log_line("Rennen: %s wieder richtig", who); break;
        case RaceEventType::Reset:
            log_line("Rennen: %s zurückgesetzt auf (%.1f, %.1f, %.1f)", who, e.pose.position.x, e.pose.position.y,
                     e.pose.position.z);
            if (e.racer == 0) chase_->cut();
            break;
        }
    }
}

void RaceSession::update(float dt) {
    input_.update();
    if (input_.pressed(GameAction::Camera)) chase_->cycle_pov();
    if (input_.pressed(GameAction::Respot)) sim_->request_player_reset();
    const bool back = ctx_.window.key_down(VK_BACK);
    if (back && !back_held_ && from_menu_) request({"menu", "", false, false});
    back_held_ = back;

    const VehicleControls controls = input_.controls();
    sim_->set_player_controls(controls);
    sim_->update(dt);
    log_events();

    const Vehicle& player = *sim_->racer(0).vehicle;
    chase_->update(chase_target_of(player), dt);
    const EngineInfo& e = player.info().engine;
    const float throttle = sim_->racer(0).ai ? 0.7f : controls.throttle;
    ctx_.audio.set_engine((player.rpm() - e.idle_rpm) / (std::max)(1.0f, e.max_rpm - e.idle_rpm), throttle);

    if (sim_->race().racer(0).finished || sim_->race().state() == RaceState::Finished) {
        finished_for_ += dt;
        if (from_menu_ && finished_for_ > kFinishLinger) request({"menu", "", false, false});
    }
    update_status(dt);
}

void RaceSession::update_status(float dt) {
    const Race& race = sim_->race();
    // Alle 5 s der Stand jedes Autos ins Log (Läufe ohne Bildschirm, -autodrive).
    log_timer_ -= dt;
    if (log_timer_ <= 0 && race.state() == RaceState::Running) {
        log_timer_ = 5.0f;
        for (size_t i = 0; i < sim_->racer_count(); ++i) {
            const Vehicle& v = *sim_->racer(i).vehicle;
            const RacerStatus& s = race.racer(i);
            log_line("Stand %s %s: (%.0f, %.0f, %.1f) %.0f km/h Gang %d, Runde %d, %.1f %%, Platz %d%s",
                     format_time(race.race_time()).c_str(), sim_->racer(i).car.c_str(), v.position().x, v.position().y,
                     v.position().z, v.speed() * 3.6f, v.gear(), s.display_lap(race.lap_target()), s.percent, s.position,
                     s.wrong_way ? ", falsch herum" : "");
        }
    }
    title_timer_ -= dt;
    if (title_timer_ > 0) return;
    title_timer_ = 0.2f;
    const RacerStatus& me = race.racer(0);
    const Vehicle& v = *sim_->racer(0).vehicle;
    char buf[256];
    if (race.state() == RaceState::Countdown) {
        std::snprintf(buf, sizeof(buf), "nfsu  |  %d  |  %s", race.countdown_digit(), sim_->track_info().name.c_str());
    } else {
        const int gear = v.gear();
        const std::string gear_text = gear < 0 ? "R" : (gear == 0 ? "N" : std::to_string(gear));
        std::snprintf(buf, sizeof(buf), "nfsu  |  Runde %d/%d  |  Platz %d/%u  |  %s  |  %.0f km/h  |  Gang %s%s%s",
                      me.display_lap(race.lap_target()), race.lap_target(), me.position, unsigned(sim_->racer_count()),
                      format_time(race.race_time()).c_str(), v.speed() * 3.6f, gear_text.c_str(),
                      me.wrong_way ? "  |  FALSCHFAHRT" : "", me.finished ? "  |  ZIEL" : "");
    }
    SetWindowTextA(ctx_.window.handle(), buf);
}

void RaceSession::draw() {
    IDirect3DDevice9* d3d = ctx_.device.get();
    const CityView view = city_view(ctx_.device, chase_->eye(), chase_->look_target(), chase_->fov_y(), reverse_);
    city_->draw(d3d, textures_, view);
    for (size_t k = 0; k < models_.size(); ++k) models_[k]->draw(d3d, textures_, sim_->racer(k).vehicle->world_matrix());
    if (walls_) walls_->draw(d3d, chase_->eye(), 120.0f);
}

}  // namespace nfsu::app
