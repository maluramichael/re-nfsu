#include "post_race.h"

#include <algorithm>
#include <cstdio>
#include <numeric>

#include "career_direct.h"
#include "career_store.h"
#include "core/log.h"
#include "frontend/post_race_screens.h"
#include "game/career_race.h"
#include "movie_mode.h"
#include "options.h"

namespace nfsu::app {
namespace {

constexpr float kPilotPage = 2.0f;  // Sekunden Spielzeit je Seite im Prüflauf
constexpr float kAutoPage = 0.1f;   // -autocareer

std::string format_time(double s) {
    char buf[32];
    const int m = int(s / 60);
    std::snprintf(buf, sizeof(buf), "%d:%05.2f", m, s - m * 60);
    return buf;
}

// Ergebnis ohne Punktwertung: je Platz Name, Auto, Zeit, Abstand zum Ersten und beste Runde; beim Driften die
// Punkte der Rangliste statt der Zeit.
std::vector<frontend::ResultRow> time_rows(const RaceSimulation& sim, const CareerRun* run,
                                           const frontend::LanguageTable& language, const std::string& player) {
    auto name_of = [&](int id, const std::string& fallback) {
        const CareerEntrant* e = run ? run->entrant(id) : nullptr;
        return e ? e->name : fallback;
    };
    auto car_of = [&](int id, const std::string& fallback) {
        const CareerEntrant* e = run ? run->entrant(id) : nullptr;
        return e ? e->car : fallback;
    };
    std::vector<frontend::ResultRow> rows;
    if (const DriftScoring* d = sim.drift()) {
        for (const DriftScore& s : d->leaderboard()) {
            frontend::ResultRow r;
            r.name = s.human ? player : name_of(s.id, s.name);
            r.car = s.human ? sim.racer(0).car : car_of(s.id, s.name);
            r.time = std::to_string(int(s.points));
            if (s.human && d->best() > 0) r.best = "Best " + std::to_string(int(d->best()));
            rows.push_back(std::move(r));
        }
        return rows;
    }
    const Race& race = sim.race();
    std::vector<size_t> order(sim.racer_count());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(),
                     [&](size_t a, size_t b) { return race.racer(a).position < race.racer(b).position; });
    const double winner = !order.empty() && race.racer(order[0]).finished ? race.racer(order[0]).finish_time : 0;
    for (size_t place = 0; place < order.size(); ++place) {
        const size_t k = order[place];
        const RacerStatus& s = race.racer(k);
        const int id = k == 0 ? 0 : 100 + int(k) - 1;
        frontend::ResultRow r;
        r.name = k == 0 ? player : name_of(id, sim.racer(k).car);
        r.car = sim.racer(k).car;
        r.time = s.finished ? format_time(s.finish_time) : "--:--.--";
        if (s.finished && !s.knocked_out && !s.retired && place > 0 && winner > 0)
            r.lead = "+" + format_time(s.finish_time - winner);
        if (s.knocked_out) {  // 0x49d5b0, Zustand 3: "Knocked Out" statt der Zeit
            const std::u16string* text = language.find(0x5d82dba2);
            r.time = text ? frontend::to_utf8(*text) : "Knocked Out";
        }
        if (s.retired) {  // Drag: Grund statt Zeit
            const bool blown = s.retired == kDragBlownEngine;
            const std::u16string* text = language.find(blown ? kBlownEngineLabel : kTotaledLabel);
            r.time = text ? frontend::to_utf8(*text) : blown ? "Blown Engine" : "Totaled!";
        }
        if (s.best_lap > 0) r.best = format_time(s.best_lap);
        rows.push_back(std::move(r));
    }
    return rows;
}

}  // namespace

std::string player_name(const Context& ctx) {
    return ctx.career ? ctx.career->player_name() : "Player";
}

ModeRequest career_race_request(const CareerStore& store) {
    const CareerRun& run = *store.run;
    ModeRequest next;
    next.mode = "race";
    next.track = std::to_string(run.stage().track);
    next.reverse = run.stage().reverse != 0;
    next.from_menu = true;
    next.event = career_mode_event_name(run.event().mode);
    next.car = run.entrants().front().car;
    next.career = true;
    next.levels = store.career->levels();  // eingebaute Leistungsteile
    if (next.car == store.career->car()) next.car_parts = store.career->garage().career;
    log_line("Karriere: Event %u, Etappe %d von %d, Strecke %d%s, %s, %d Runde(n), %u Gegner, Schwierigkeit %d",
             run.event().id, run.stage_index() + 1, run.stage_count(), run.stage().track,
             next.reverse ? " rückwärts" : "", next.event.c_str(), int(run.stage().laps),
             unsigned(run.entrants().size() - 1), run.difficulty());
    for (size_t k = 1; k < run.entrants().size(); ++k) {
        const CarPreset* preset = find_car_preset(store.presets, run.entrants()[k].preset);
        log_line("Karriere: Gegner %s fährt %s (Preset %s)", run.entrants()[k].name.c_str(),
                 run.entrants()[k].car.c_str(), preset ? preset->key.c_str() : "unbekannt");
    }
    return next;
}

ModeRequest leave_career_race(Context& ctx) {
    ModeRequest back{"menu", "", false, false};
    if (!ctx.career || !ctx.career->career || !ctx.career->run) return back;
    Career& career = *ctx.career->career;
    const CareerEvent event = ctx.career->run->event();
    const uint32_t id = event.id;
    const bool won = finish_career_run(career, *ctx.career->run);
    ctx.career->run.reset();
    log_line("Karriere: Event %u %s, Bargeld %.0f", id, won ? "gewonnen" : "verloren", career.cash());
    ctx.career->save();
    // -event-id, -autocareer: kein Menü, keine Filme.
    if (career_direct(ctx.options)) return continue_career_direct(ctx, event, won);
    back.career_return = true;
    // Zurück in den Knotenpunkt über den Sieg- oder Niederlagenfilm (MU_UG_NewCareerExtroFMV).
    return with_movies(ctx.options.data_dir, {won ? event.movie_won : event.movie_lost}, back);
}

PostRace::PostRace(Context& ctx, hud::Hud& hud, const RaceSimulation& sim, const ModeRequest& request)
    : ctx_(ctx), hud_(hud), sim_(sim), request_(request) {
    if (request.career && ctx.career) run_ = ctx.career->run.get();
    if (run_) {
        std::vector<StageRow> rows = career_stage_rows(sim, *run_);
        // Prüfschalter: Drag, Drift und Time-Trial kann der Prüfpilot nicht (sicher) gewinnen.
        const uint32_t mode = run_->event().mode;
        if (ctx.options.autocareer > 0 && ctx.options.test_pilot && (mode == 1 || mode == 3 || mode == 4) &&
            !career_stage_won(*run_, rows)) {
            for (const StageRow& r : rows)
                if (r.id == 0)
                    log_line("Autocareer: Etappe %d von Event %u als Sieg gewertet (gefahren: Platz %d, %.1f s%s)",
                             run_->stage_index() + 1, run_->event().id, r.place, r.time,
                             r.finished ? "" : ", nicht im Ziel");
            rows = career_forced_win(*run_, std::move(rows));
            ctx.career->direct.event_forced = true;
        }
        run_->record_stage(std::move(rows));
        for (const StageRow& r : run_->rows(run_->stage_index())) {
            const CareerEntrant* e = run_->entrant(r.id);
            log_line("Karriere: Platz %d %s (%s)%s, Punkte %d, gesamt %d", r.place, e ? e->name.c_str() : "?",
                     e ? e->car.c_str() : "?", r.finished ? "" : ", nicht im Ziel", run_->stage_points(r.id),
                     run_->total_points(r.id));
        }
    }
    show_results();
}

void PostRace::show_results() {
    page_ = Page::Results;
    shown_for_ = 0;
    frontend::PackagePlayer* p = hud_.show_screen("PostRaceResults.fng");
    const bool tournament = run_ && run_->is_tournament();
    frontend::fill_post_race_results(*p,
                                     tournament ? frontend::tournament_rows(*run_, false)
                                                : time_rows(sim_, run_, hud_.language(), player_name(ctx_)),
                                     hud_.language());
    log_line("Rennen: Ergebnis");
}

// Fahrer in der Reihenfolge des Rennens, 0 = Spieler.
void PostRace::show_drag_stats(size_t racer) {
    page_ = Page::DragStats;
    shown_for_ = 0;
    stats_racer_ = racer;
    const Race& race = sim_.race();
    const RacerStatus& r = race.racer(racer);
    const DragCar& c = sim_.drag()->car(racer);
    const CareerEntrant* entrant = run_ && racer > 0 ? run_->entrant(100 + int(racer) - 1) : nullptr;
    double winner = 0;
    for (size_t k = 0; k < sim_.racer_count(); ++k)
        if (race.racer(k).finish_place == 1 && !race.racer(k).retired) winner = race.racer(k).finish_time;

    frontend::DragStats s;
    s.name = racer == 0 ? player_name(ctx_) : entrant ? entrant->name : sim_.racer(racer).car;
    const bool home = r.finished && !r.retired;
    s.place = r.finished ? r.finish_place : 0;
    if (r.retired) s.retired_label = r.retired == kDragBlownEngine ? kBlownEngineLabel : kTotaledLabel;
    s.time = home ? format_time(r.finish_time) : "--:--.--";
    s.behind = home && winner > 0 && r.finish_place > 1 ? "+" + format_time(r.finish_time - winner) : "--";
    s.top_speed_kmh = int(c.top_speed * 3.6f);
    s.perfect = c.perfect;
    s.shifts = c.shifts;
    frontend::fill_drag_stats(*hud_.show_screen("PostRaceStats.fng"), s);
    log_line("Rennen: Statistik %s %s, Höchsttempo %d km/h, %d von %d Schaltungen perfekt",
             sim_.racer(racer).car.c_str(), home ? s.time.c_str() : "ohne Zeit", s.top_speed_kmh, s.perfect, s.shifts);
}

void PostRace::show_standings() {
    page_ = Page::Standings;
    shown_for_ = 0;
    frontend::PackagePlayer* p = hud_.show_screen("PostRaceResults.fng");
    frontend::fill_post_race_results(*p, frontend::tournament_rows(*run_, true), hud_.language());
    log_line("Karriere: Gesamtwertung nach Etappe %d von %d", run_->stage_index() + 1, run_->stage_count());
}

void PostRace::show_menu() {
    page_ = Page::Menu;
    shown_for_ = 0;
    buttons_ = post_race_buttons(*run_);
    frontend::fill_post_race_menu(*hud_.show_screen("PostRaceMenu.fng"), buttons_);
    log_line("Karriere: Menü nach dem Rennen (%u Knöpfe)", unsigned(buttons_.size()));
}

std::optional<ModeRequest> PostRace::choose(PostRaceAction action) {
    switch (action) {
        case PostRaceAction::Continue:
        case PostRaceAction::QuitTournament:
            return leave_career_race(ctx_);
        case PostRaceAction::NextRace:
            if (!run_->advance()) return std::nullopt;
            return career_race_request(*ctx_.career);
        case PostRaceAction::Restart:
        case PostRaceAction::RestartRace:
            run_->restart_stage();
            return career_race_request(*ctx_.career);
        case PostRaceAction::RestartEvent:
            run_->restart_event();
            return career_race_request(*ctx_.career);
        case PostRaceAction::Statistics:
            break;
    }
    return std::nullopt;
}

std::optional<ModeRequest> PostRace::update(const PostRaceKeys& keys, float dt) {
    shown_for_ += dt;
    const bool pilot =
        ctx_.options.autocareer > 0 ? shown_for_ > kAutoPage : ctx_.options.test_pilot && shown_for_ > kPilotPage;
    if (page_ != Page::Menu) {
        if (page_ == Page::DragStats) {
            const size_t n = sim_.racer_count();
            if (keys.left) show_drag_stats((stats_racer_ + n - 1) % n);
            if (keys.right) show_drag_stats((stats_racer_ + 1) % n);
        }
        if (!keys.accept && !keys.back && !pilot) return std::nullopt;
        if (page_ == Page::Results && sim_.drag()) {
            show_drag_stats(0);
            return std::nullopt;
        }
        if (!run_) return ModeRequest{"menu", "", false, false};
        if (page_ != Page::Standings && run_->is_tournament())
            show_standings();
        else
            show_menu();
        return std::nullopt;
    }
    frontend::PackagePlayer* p = hud_.screen();
    if (keys.up) p->move_focus(0, -1);
    if (keys.down) p->move_focus(0, 1);
    if (!keys.accept && !pilot) return std::nullopt;
    const int i = frontend::post_race_focused(*p);
    if (i < 0 || size_t(i) >= buttons_.size()) return std::nullopt;
    shown_for_ = 0;
    return choose(buttons_[size_t(i)].action);
}

}  // namespace nfsu::app
