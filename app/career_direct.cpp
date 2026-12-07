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

ModeRequest begin_career_event(CareerStore& store, uint32_t id, int difficulty) {
    Career& c = *store.career;
    const CareerEvent* e = c.event(id);
    if (!e || e->stages.empty()) throw std::runtime_error("Unknown career event " + std::to_string(id));
    c.set_difficulty(difficulty);
    c.start_event(id);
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
    const uint32_t id = uint32_t(ctx.options.event_id);
    c.refresh_open_events();
    if (c.event(id) && c.status(id) != EventStatus::Open)
        log_line("Karriere: Event %u ist in diesem Spielstand nicht offen, es wird trotzdem gefahren", id);
    return begin_career_event(store, id, ctx.options.difficulty);
}

}  // namespace nfsu::app
