#include "post_race.h"

#include "assets/chunk.h"
#include "career_direct.h"
#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "game/car_reputation.h"
#include "game/career_race.h"
#include "game/magazines.h"
#include "game/reward_parts.h"
#include "game_audio.h"
#include "movie_mode.h"
#include "net_play.h"
#include "options.h"
#include "scene_util.h"

namespace nfsu::app {
namespace {

constexpr float kDirectPage = 2.0f;  // Sekunden je Seite bei -event-id mit -autodrive

// Siegfilm nach dem Rennen (MU_UG_NewCareerExtroFMV 0x4e87e3): im Prolog trägt der Name ein Suffix, _S solange der
// Fahrer noch kein Karriereauto hat, sonst _E (Wort [0x76026c], gesetzt beim Autokauf 0x5a2540). Alle anderen Namen
// bleiben, wie sie sind. Die Niederlage zeigt den Namen ohne Suffix (02_FAN), dazu gibt es keine Datei.
std::string story_won_film(const CareerEvent& event, const Career& career) {
    if (event.id != 0 || event.movie_won.empty()) return event.movie_won;
    return event.movie_won + (career.car().empty() ? "_S" : "_E");
}

// Places and points of the race that just ended, for a career event as for a series.
void record_run_stage(CareerRun& run, const RaceSimulation& sim) {
    run.record_stage(career_stage_rows(sim, run));
    for (const StageRow& r : run.rows(run.stage_index())) {
        const CareerEntrant* e = run.entrant(r.id);
        log_line("Karriere: Platz %d %s (%s)%s, Punkte %d, gesamt %d", r.place, e ? e->name.c_str() : "?",
                 e ? e->car.c_str() : "?", r.finished ? "" : ", nicht im Ziel", run.stage_points(r.id),
                 run.total_points(r.id));
    }
}

// The race of the current stage of a series.
ModeRequest series_race(ModeRequest race) {
    const CareerStage& stage = race.series->stage();
    race.track = std::to_string(stage.track);
    race.reverse = stage.reverse != 0;
    log_line("Series: race %d of %d, track %d%s, %d laps", race.series->stage_index() + 1, race.series->stage_count(),
             int(stage.track), race.reverse ? " in reverse" : "", int(stage.laps));
    return race;
}

}  // namespace

std::string player_name(const Context& ctx) {
    if (ctx.net) return ctx.net->own_name();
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
    next.junkman = store.career->junkman();
    next.turbo_brand = store.career->turbo_brand();
    if (const CarPreset* forced = find_car_preset(store.presets, run.entrants().front().preset))
        next.car_parts = forced->parts;  // Prolog: Auto und Anbauteile des Presets
    else if (next.car == store.career->car())
        next.car_parts = store.career->garage().career;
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

ModeRequest first_series_race(const Context& ctx, ModeRequest race, const std::vector<QuickRaceStage>& stages) {
    const CarCatalog catalog(ctx.options.data_dir);
    race.series = std::make_shared<CareerRun>(
        quick_race_series(stages, race.options ? race.options->skill : 1, {0, player_name(ctx), race.car, 0},
                          pick_opponents(catalog, race.car, ctx.options.opponents)));
    return series_race(std::move(race));
}

ModeRequest leave_career_race(Context& ctx) {
    ModeRequest back{"menu", "", false, false};
    if (!ctx.career || !ctx.career->career || !ctx.career->run) return back;
    Career& career = *ctx.career->career;
    const CareerEvent event = ctx.career->run->event();
    const uint32_t id = event.id;
    const bool won = finish_career_run(career, *ctx.career->run);
    ctx.career->run.reset();
    const bool reward =
        won && reward_giver(event) != RewardGiver::None && ctx.career == ctx.home_career && !career_direct(ctx.options);
    if (reward) career.set_pending_reward(id);
    log_line("Karriere: Event %u %s, Bargeld %.0f", id, won ? "gewonnen" : "verloren", career.cash());
    ctx.career->save();
    // The line after some won events, as the result screen closes (0x49bad9).
    if (won) ctx.audio.say("result " + std::to_string(id));
    // -event-id: kein Menü, keine Filme, danach Ende.
    if (career_direct(ctx.options)) {
        ModeRequest quit;
        quit.mode = "quit";
        return quit;
    }
    back.career_return = ctx.career == ctx.home_career;  // after a teleporter jump: main menu
    if (reward) return back;  // the menu shows the reward first and asks for the movie of the event after it
    // Zurück in den Knotenpunkt über den Sieg- oder Niederlagenfilm (MU_UG_NewCareerExtroFMV).
    return with_movies(ctx.options.data_dir, ctx.language, {won ? story_won_film(event, career) : event.movie_lost},
                       back);
}

PostRace::PostRace(Context& ctx, hud::Hud& hud, const RaceSimulation& sim, const ModeRequest& request)
    : ctx_(ctx), request_(request), laps_(sim.race().lap_target()) {
    CareerRun* run = request.career && ctx.career ? ctx.career->run.get() : request.series.get();
    if (run) record_run_stage(*run, sim);
    flow_ = std::make_unique<frontend::ResultsFlow>(
        [&hud](const std::string& package) { return hud.show_screen(package); }, sim, run,
        frontend::ResultTexts{hud.language(), ctx.language.time_style, player_name(ctx)});
    flow_->set_bar(hud.package("PC_menubar.fng"), hud.package("GenericDialog.fng"));
    show_reputation();
    // -event-id ohne Tastatur: die Seiten laufen allein weiter.
    if (career_direct(ctx.options) && ctx.options.autodrive) flow_->set_auto_advance(kDirectPage);
    // Style-Punkte, in der Karriere wie im Schnellrennen (0x496f00). A split screen race books nothing into the
    // profile: two people drove it (own rule).
    if (ctx.career && ctx.career->career && sim.humans() == 1) {
        const ChunkFile globalb = ChunkFile::load(path_join(ctx.options.data_dir, "Global\\GLOBALB.BUN"));
        style_rewards_ = load_style_rewards(globalb);
        // Faktor: die Rufsterne des gefahrenen Autos (0x4b4bc6, 0x496f00).
        const Career& career = *ctx.career->career;
        const float stars = car_reputation(CarPartDatabase::load(globalb), career.prices(), request.car_parts);
        style_points_ = style_award(sim.style().total(), stars);
        stats_.record_race(sim, style_points_);
        // Streckenrekord, in der Karriere wie im Schnellrennen (0x4aa0d9).
        const RacerStatus& me = sim.race().racer(0);
        RaceRecordInput result;
        result.reverse = sim.race().config().reverse;
        result.difficulty = run ? run->difficulty() : request.options ? request.options->skill : ctx.options.difficulty;
        result.best_lap = me.best_lap;
        result.drift_points = sim.drift() ? int(sim.drift()->total()) : 0;
        result.laps = me.max_lap;
        record_slot_ = record_magazine_slot(sim.track_info(), result);
        // Best time of the profile, right after the race and also before a restart (0x4a9e70, called from 0x423f56).
        if (ctx.career->career->records().add_race(sim)) {
            log_line("Race: new record on track %d (%d laps)", int(sim.track_info().id), sim.race().lap_target());
            ctx.career->save();
        }
        log_line("Style: %d Punkte im Rennen, Ruf %.2f", sim.style().total(), stars);
        flow_->set_style(frontend::style_result(sim.style(), career.style_points(), style_rewards_, stars));
    }
}

void PostRace::show_reputation() {
    if (!ctx_.net) return;
    flow_->set_reputation(ctx_.net->reputation_after(laps_) - net_reputation(ctx_));
    // Test runs go on alone, but not while others are driving: the game of a host ends with him.
    if (ctx_.options.autodrive && ctx_.net->complete()) flow_->set_auto_advance(kDirectPage);
}

void PostRace::refresh() {
    show_reputation();
    flow_->refresh();
}

void PostRace::draw_windows(hud::Hud& hud, const ScreenRect& ui) const {
    if (const frontend::PackagePlayer* bar = flow_->bar()) hud.draw_package(*bar, ui);
    if (const frontend::PackagePlayer* question = flow_->question()) hud.draw_package(*question, ui);
}

std::optional<ModeRequest> PostRace::update(const frontend::ResultsKeys& keys, float dt) {
    const std::optional<frontend::ResultsExit> exit = flow_->update(keys, dt);
    if (!exit) return std::nullopt;
    const bool counted = ctx_.career && ctx_.career->career && !flow_->restarted();
    if (counted && ctx_.net) {
        const int before = net_reputation(ctx_), after = ctx_.net->reputation_after(laps_);
        log_line("Online reputation: %d, before the race %d", after, before);
        ctx_.career->career->set_online_reputation(after);
    }
    if (counted) {
        ctx_.career->career->stats().add(stats_);
        ctx_.career->career->grant_magazine(record_slot_);
        ctx_.career->save();
    }
    if (counted) {  // also without points: it makes the vinyls of the race before old (0x49ed3d)
        Career& career = *ctx_.career->career;
        const size_t unlocked = book_style_points(career, style_rewards_, style_points_).size();
        log_line("Style: +%d Punkte, jetzt %d, %u neu freigeschaltet", style_points_, career.style_points(),
                 unsigned(unlocked));
        ctx_.career->save();
    }
    switch (*exit) {
        case frontend::ResultsExit::LeaveEvent:
            if (request_.series) break;
            return leave_career_race(ctx_);
        case frontend::ResultsExit::RunStage:
            if (request_.series) return series_race(request_);
            if (!ctx_.career) break;
            return career_race_request(*ctx_.career);
        case frontend::ResultsExit::Quit:
            return ModeRequest{"quit", "", false, false};
        case frontend::ResultsExit::Menu:
            break;
    }
    return menu_after_race(ctx_);
}

}  // namespace nfsu::app
