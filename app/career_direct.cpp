#include "career_direct.h"

#include <stdexcept>
#include <string>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "career_store.h"
#include "core/file.h"
#include "core/log.h"
#include "game/career_race.h"
#include "options.h"
#include "post_race.h"

namespace nfsu::app {
namespace {

const char* mode_name(const CareerEvent& e) {
    return e.kind == 8 ? "safety race" : e.mode == 4 ? "time trial" : career_mode_event_name(e.mode);
}

int percent_done(const Career& c) {
    int won = 0, total = 0;
    for (const CareerEvent& e : c.events())
        if (e.kind != 8) ++total, won += c.status(e.id) == EventStatus::Won;
    return total ? won * 100 / total : 0;
}

ModeRequest quit_request() {
    ModeRequest r;
    r.mode = "quit";
    return r;
}

ModeRequest summary(CareerStore& store, const char* why) {
    const DirectRun& d = store.direct;
    const Career& c = *store.career;
    log_line(
        "Autocareer fertig (%s): %d Events gefahren, %d gewonnen (davon %d nur als Sieg gewertet), %d verloren, "
        "Bargeld %.0f, %d %% der Karriere%s",
        why, d.driven, d.won, d.forced, d.lost, c.cash(), percent_done(c), c.finished() ? ", Finale gewonnen" : "");
    return quit_request();
}

ModeRequest next_auto(Context& ctx) {
    CareerStore& store = *ctx.career;
    Career& c = *store.career;
    if (store.direct.driven >= ctx.options.autocareer) return summary(store, "Anzahl erreicht");
    const float cash = c.cash();
    const uint32_t id = c.next_event();
    if (c.cash() != cash) {
        log_line("Autocareer: Leistungsteile gekauft für %.0f, Bargeld %.0f", cash - c.cash(), c.cash());
        store.save();
    }
    if (!id) return summary(store, c.finished() ? "Karriere durchgespielt" : "nichts mehr fahrbar");
    return begin_career_event(store, id, ctx.options.difficulty);
}

}  // namespace

ModeRequest begin_career_event(CareerStore& store, uint32_t id, int difficulty) {
    Career& c = *store.career;
    const CareerEvent* e = c.event(id);
    if (!e || e->stages.empty()) throw std::runtime_error("Unknown career event " + std::to_string(id));
    c.set_difficulty(difficulty);
    c.start_event(id);
    store.direct.event_forced = false;
    store.run =
        std::make_unique<CareerRun>(*e, difficulty, career_entrants(*e, c.car(), store.presets, store.player_name()));
    return career_race_request(store);
}

ModeRequest start_career_direct(Context& ctx) {
    if (!ctx.career || !ctx.career->career) throw std::runtime_error("No career data (FrontEnd/FrontB.lzc)");
    CareerStore& store = *ctx.career;
    Career& c = *store.career;
    if (!c.active()) {
        const std::vector<CarTypeInfo> cars =
            load_car_types(ChunkFile::load(path_join(ctx.options.data_dir, "Global\\GLOBALB.BUN")));
        const CarTypeInfo& car = cars.at(kCareerStartCar);
        c.new_game(car.name, ctx.options.difficulty, car.price);
        log_line("Karriere: neue Karriere, Auto %s, Bargeld %.0f", car.name.c_str(), c.cash());
        store.save();
    }
    if (ctx.options.autocareer > 0) return next_auto(ctx);
    const uint32_t id = uint32_t(ctx.options.event_id);
    c.refresh_open_events();
    if (c.event(id) && c.status(id) != EventStatus::Open)
        log_line("Karriere: Event %u ist in diesem Spielstand nicht offen, es wird trotzdem gefahren", id);
    return begin_career_event(store, id, ctx.options.difficulty);
}

ModeRequest continue_career_direct(Context& ctx, const CareerEvent& event, bool won) {
    CareerStore& store = *ctx.career;
    if (ctx.options.autocareer <= 0) return quit_request();
    DirectRun& d = store.direct;
    ++d.driven;
    d.won += won;
    d.lost += !won;
    d.forced += won && d.event_forced;
    log_line("Autocareer %d/%d: Event %u (%s, %u Etappe(n)) %s%s, Bargeld %.0f, %d %%", d.driven,
             ctx.options.autocareer, event.id, mode_name(event), unsigned(event.stages.size()),
             won ? "gewonnen" : "verloren", d.event_forced ? " [ALS SIEG GEWERTET, Prüfschalter]" : "",
             store.career->cash(), percent_done(*store.career));
    if (!won && d.last_lost == event.id) return summary(store, "dasselbe Event zweimal verloren");
    d.last_lost = won ? 0 : event.id;
    return next_auto(ctx);
}

}  // namespace nfsu::app
