#include "post_race.h"

#include "assets/chunk.h"
#include "career_direct.h"
#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "game/career_race.h"
#include "movie_mode.h"
#include "options.h"

namespace nfsu::app {
namespace {

constexpr float kPilotPage = 2.0f;  // Sekunden Spielzeit je Seite im Prüflauf
constexpr float kAutoPage = 0.1f;   // -autocareer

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

PostRace::PostRace(Context& ctx, hud::Hud& hud, const RaceSimulation& sim, const ModeRequest& request) : ctx_(ctx) {
    CareerRun* run = request.career && ctx.career ? ctx.career->run.get() : nullptr;
    if (run) {
        std::vector<StageRow> rows = career_stage_rows(sim, *run);
        // Prüfschalter: Drag, Drift und Time-Trial kann der Prüfpilot nicht (sicher) gewinnen.
        const uint32_t mode = run->event().mode;
        if (ctx.options.autocareer > 0 && ctx.options.test_pilot && (mode == 1 || mode == 3 || mode == 4) &&
            !career_stage_won(*run, rows)) {
            for (const StageRow& r : rows)
                if (r.id == 0)
                    log_line("Autocareer: Etappe %d von Event %u als Sieg gewertet (gefahren: Platz %d, %.1f s%s)",
                             run->stage_index() + 1, run->event().id, r.place, r.time,
                             r.finished ? "" : ", nicht im Ziel");
            rows = career_forced_win(*run, std::move(rows));
            ctx.career->direct.event_forced = true;
        }
        run->record_stage(std::move(rows));
        for (const StageRow& r : run->rows(run->stage_index())) {
            const CareerEntrant* e = run->entrant(r.id);
            log_line("Karriere: Platz %d %s (%s)%s, Punkte %d, gesamt %d", r.place, e ? e->name.c_str() : "?",
                     e ? e->car.c_str() : "?", r.finished ? "" : ", nicht im Ziel", run->stage_points(r.id),
                     run->total_points(r.id));
        }
    }
    flow_ =
        std::make_unique<frontend::ResultsFlow>([&hud](const std::string& package) { return hud.show_screen(package); },
                                                hud.language(), sim, run, player_name(ctx));
    flow_->set_auto_advance(ctx.options.autocareer > 0 ? kAutoPage : ctx.options.test_pilot ? kPilotPage : 0.0f);
    // Style-Punkte, in der Karriere wie im Schnellrennen (0x496f00).
    if (ctx.career && ctx.career->career) {
        style_rewards_ = load_style_rewards(ChunkFile::load(path_join(ctx.options.data_dir, "Global\\GLOBALB.BUN")));
        style_points_ = style_award(sim.style().total());
        flow_->set_style(frontend::style_result(sim.style(), ctx.career->career->style_points(), style_rewards_));
    }
}

std::optional<ModeRequest> PostRace::update(const frontend::ResultsKeys& keys, float dt) {
    const std::optional<frontend::ResultsExit> exit = flow_->update(keys, dt);
    if (!exit) return std::nullopt;
    if (style_points_ > 0 && !flow_->restarted()) {
        Career& career = *ctx_.career->career;
        const size_t unlocked = book_style_points(career, style_rewards_, style_points_).size();
        log_line("Style: +%d Punkte, jetzt %d, %u neu freigeschaltet", style_points_, career.style_points(),
                 unsigned(unlocked));
        ctx_.career->save();
    }
    switch (*exit) {
        case frontend::ResultsExit::LeaveEvent:
            return leave_career_race(ctx_);
        case frontend::ResultsExit::RunStage:
            return career_race_request(*ctx_.career);
        case frontend::ResultsExit::Menu:
            break;
    }
    return ModeRequest{"menu", "", false, false};
}

}  // namespace nfsu::app
