// -mode race, what the race display reads: speed, laps, places, gaps, drift and style points of this frame.
#include <algorithm>
#include <cmath>

#include "audio/song_titles.h"
#include "career_store.h"
#include "core/hash.h"
#include "frontend/race_results.h"
#include "game/lap_time_table.h"
#include "game_audio.h"
#include "race_mode.h"

namespace nfsu::app {
namespace {

constexpr uint32_t kKnockedOutLabel = 0x5d82dba2, kFinishedLabel = 0xd4293449, kDisconnectedLabel = 0xa7db717f;

// Text of the car name (0x4c2a50): CAR_MODEL_NAME_<car>. The TIBURON has one text per region; which one the original
// takes depends on the version of the game, here the European one (assumption).
uint32_t car_label(const std::string& car, const frontend::LanguageTable& language) {
    for (const char* region : {"", "_EUROPE"}) {
        const uint32_t label = string_hash("CAR_MODEL_NAME_" + car + region);
        if (language.find(label)) return label;
    }
    return 0;
}

int32_t ticks(double seconds) {
    return int32_t(seconds * kTicksPerSecond);
}

}  // namespace

// One line of the leaderboard: names as on the results page (career opponents have one, others the car).
hud::HudState::BoardRow RaceSession::board_row(int id, const std::string& car, bool human, int points) const {
    const CareerRun* run = request_.career && ctx_.career ? ctx_.career->run.get() : nullptr;
    const CareerEntrant* e = run && !human ? run->entrant(id) : nullptr;
    hud::HudState::BoardRow row;
    row.name = human ? player_name(ctx_) : e ? e->name : net_name(id, car);
    row.points = points;
    row.human = human;
    row.car_label = car_label(e ? e->car : car, views_[0].hud->language());
    return row;
}

// Names of the players in a race between games, else the car.
std::string RaceSession::net_name(int id, const std::string& car) const {
    if (!net_race_) return car;
    const size_t racer = sim_->drift() ? size_t(id) : size_t(id - 100 + 1);
    return sim_->racer(racer).name;
}

// Split time and leaderboard: gaps along the racing line (game/lap_time_table).
void RaceSession::add_race_info(hud::HudState& s, size_t player) {
    const Race& race = sim_->race();
    const RacerStatus& me = race.racer(player);
    s.checkpoint = (std::max)(0, me.max_checkpoint);
    s.laps_timed = int(me.lap_times.size());
    if (s.laps_timed >= 2) s.previous_lap_ticks = ticks(me.lap_times[size_t(s.laps_timed) - 2]);
    if (!split()) s.drift_milestone = sim_->take_drift_milestone();
    const std::vector<int> order = race.standings();
    const auto gap = [&](const RacerStatus& a, const RacerStatus& b) {
        return int32_t(std::floor(time_gap(sim_->lap_time_table(), a, b, race.race_time()) * kTicksPerSecond + 0.5));
    };
    if (order.size() > 1) {
        s.has_reference = true;
        s.reference_gap_ticks = gap(me, race.racer(size_t(order[me.position == 1 ? 1 : 0])));
    }
    if (sim_->drift()) return;  // the drift ranking fills the rows
    for (const int k : order) {
        const RacerStatus& r = race.racer(size_t(k));
        const bool human = size_t(k) < players_;
        hud::HudState::BoardRow row = board_row(k == 0 ? 0 : 100 + k - 1, sim_->racer(size_t(k)).car, human, 0);
        if (split()) row.name = frontend::split_player_name(views_[player].hud->language(), size_t(k));
        // Racer +0x10, table 0x4a33f8. The other states exist only in drag and online races.
        if (r.knocked_out)
            row.status = kKnockedOutLabel;
        else if (r.retired == kDisconnected)
            row.status = kDisconnectedLabel;
        else if (r.finished)
            row.status = kFinishedLabel;
        else
            row.gap_ticks = gap(r, me);
        s.board.push_back(std::move(row));
    }
}

void RaceSession::add_car_info(hud::HudState& s, size_t player) const {
    const Vehicle& v = *sim_->racer(player).vehicle;
    const EngineInfo& e = v.info().engine;
    s.rpm = v.rpm();
    s.idle_rpm = e.idle_rpm;
    s.redline_rpm = e.redline_rpm;
    s.max_rpm = e.max_rpm;
    s.speed = v.speed();
    s.metric = !ctx_.settings.options.speed_in_mph;
    s.gear = v.gear();
    s.shift_pending = v.shifting();
    s.shift_up_rpm = v.gear() >= 1 ? v.shift_up_rpm(v.gear()) : 0.0f;
    s.shift_class = v.performance_class();
    s.nitro_seconds = v.nitrous_total();  // car+0x3f0 = CarState+0x3b0
    s.nitro_left = v.nitrous_left();
    s.shift_light_mode = !views_[player].input.automatic();  // Schaltlicht nur mit Schaltgetriebe (Spieler +0x23)
}

void RaceSession::add_lap_info(hud::HudState& s, size_t player) const {
    const Race& race = sim_->race();
    const RacerStatus& me = race.racer(player);
    s.laps_done = (std::max)(0, me.display_lap(race.lap_target()) - 1);
    s.laps_total = race.lap_target();
    s.free_run = race.config().free_run;
    s.open_route = race.config().open;
    s.clock_ticks = ticks(clock_);
    s.race_ticks = ticks(race.race_time());
    if (race_begin_ > 0) s.lap_start_ticks = ticks(race_begin_ + me.lap_start_time);
    if (sim_->time_limit() > 0) s.time_limit_ticks = ticks(sim_->time_limit());
    s.best_lap_ticks = me.best_lap > 0 ? ticks(me.best_lap) : kUnsetTicks;
    s.last_lap_ticks = me.lap_times.empty() ? hud::kNoTime : ticks(me.lap_times.back());
    s.position = me.position;
    s.racers = int(race.racer_count());
    // Rennen +0x24 minus ausgeschiedene Fahrer (Zustand 3).
    for (size_t k = 0; k < race.racer_count(); ++k) s.racers -= race.racer(k).knocked_out ? 1 : 0;
    s.countdown_begin = countdown_begin_ > 0 ? ticks(countdown_begin_) : hud::kNoTime;
    s.race_begin = race_begin_ > 0 ? ticks(race_begin_) : hud::kNoTime;
    s.countdown_step = race.config().countdown_step;
    s.wrong_way = me.wrong_way;
    s.race_over = me.finished;
    s.racer_state = me.knocked_out ? 3 : 0;
    s.finished = me.finished;
}

void RaceSession::add_drift_info(hud::HudState& s, const DriftScoring& d, size_t player) const {
    const Vehicle& v = *sim_->racer(player).vehicle;
    s.drift = true;
    s.drift_multiplier = d.multiplier();
    s.drift_threshold = d.next_threshold();
    s.drift_current = int(d.current());
    s.drift_total = int(d.total());
    s.drift_banked = d.banked();
    s.drift_dropped = d.dropped();
    s.drift_losing = d.losing_multiplier();
    s.drift_too_slow = d.too_slow_to_gain();
    // DriftGauge 0x4a7b00: |Schräglauf| in Grad, 0 bei Rückwärtsfahrt, höchstens 90.
    s.drift_angle = v.forward_speed() < 0 ? 0.0f : (std::min)(90.0f, std::fabs(v.slip_angle()) * 57.29578f);
    if (!split()) {
        for (const DriftScore& r : d.leaderboard())
            s.board.push_back(board_row(r.id,
                                        r.human     ? sim_->racer(0).car
                                        : net_race_ ? sim_->racer(size_t(r.id)).car
                                                    : r.name,
                                        r.human, int(r.points)));
        s.position = d.player_place();
        s.racers = int(d.leaderboard().size());
        return;
    }
    // Split screen: the two players against each other, player 1 ahead on equal points.
    const int points[2] = {int(sim_->drift(0)->total()), int(sim_->drift(1)->total())};
    const size_t leader = points[1] > points[0] ? 1 : 0;
    for (const size_t k : {leader, 1 - leader}) {
        hud::HudState::BoardRow row = board_row(k == 0 ? 0 : 100, sim_->racer(k).car, true, points[k]);
        row.name = frontend::split_player_name(views_[player].hud->language(), k);
        row.human = k == player;
        s.board.push_back(std::move(row));
    }
    s.position = player == leader ? 1 : 2;
    s.racers = 2;
}

void RaceSession::add_drag_info(hud::HudState& s, const DragRace& d, size_t player) const {
    const Vehicle& v = *sim_->racer(player).vehicle;
    const DragCar& car = d.car(player);
    s.drag = true;
    s.engine_heat = v.engine_heat();
    s.shift_up_rpm = v.gear() >= 0 ? v.shift_up_rpm(v.gear()) : 0.0f;  // auch im Leerlauf (Anfahrdrehzahl)
    s.shift_window = v.shift_window();
    s.shift_message = car.message;
    s.shift_message_count = car.message_count;
    s.over_rev = v.shift_quality() < 0 && v.rpm() > v.info().engine.redline_rpm;
    const int retired = sim_->race().racer(player).retired;
    if (retired) s.race_over_label = retired == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel;
}

// Cars, start and finish line on the track map.
void RaceSession::add_map_info(hud::HudState& s, size_t player) const {
    const Race& race = sim_->race();
    const float from = race.boundaries()[size_t(race.start_index())];
    const float to = race.boundaries()[size_t(race.finish_index())];
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        if (!sim_->car_visible(k)) continue;
        const Vehicle& c = *sim_->racer(k).vehicle;
        const float progress = to > from ? (race.racer(k).percent - from) / (to - from) : 0.0f;
        s.cars.push_back({c.position().x, c.position().y, c.heading(), k == player, k == player,
                          split() ? int(k) + 1 : 0, progress});
    }
    const ChaseCamera& chase = *views_[player].chase;
    const Vec3 look = chase.look_target() - chase.eye();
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
}

// Füllt die Eingabe der Rennanzeige aus Fahrzeug, Rennen und Kamera (Felder und Quellen in hud/hud_state.h).
void RaceSession::update_hud(float dt) {
    if (const std::optional<int> song = ctx_.audio.take_new_song())
        views_[0].hud->show_song(audio::song_info(*song).title, audio::song_info(*song).artist);
    const Race& race = sim_->race();
    if (race_begin_ == 0 && race.state() != RaceState::Grid && race.state() != RaceState::Countdown)
        race_begin_ = clock_ - race.race_time();
    for (size_t p = 0; p < players_; ++p) update_hud(p, dt);
}

void RaceSession::update_hud(size_t player, float dt) {
    hud::HudState s;
    add_car_info(s, player);
    add_lap_info(s, player);
    add_race_info(s, player);
    // ponytail: style points are counted for one player only, so split screen shows none.
    if (!split()) {
        s.style = true;
        s.style_total = sim_->style().total();
        for (const StyleNotice& n : sim_->take_style_notices())
            s.style_notes.push_back({n.item, n.name, int(n.points), n.level, n.continuous, n.dropped, n.banked});
    }
    if (const DriftScoring* d = sim_->drift(player)) add_drift_info(s, *d, player);
    if (const DragRace* d = sim_->drag()) add_drag_info(s, *d, player);
    add_map_info(s, player);
    views_[player].hud->update(s, dt);
}

}  // namespace nfsu::app
