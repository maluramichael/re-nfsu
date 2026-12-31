#pragma once
// A career that stands right before one event, for races that need the car a player has by then.
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "core/file.h"
#include "game/career.h"

namespace nfsu::test {

// Won up to event with this car, all free performance parts bought. The wins are given and prove nothing about the way
// there. If the event cannot be reached, next_event() of the result is not event.
inline Career career_before(const ChunkFile& frontb, const CarTypeInfo& car, uint32_t event) {
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game(car.name, 1, car.price);
    for (uint32_t id = career.next_event(); id != 0 && id != event; id = career.next_event()) {
        career.start_event(id);
        career.win_event(id, 1);
    }
    career.buy_unlocked_upgrades();
    return career;
}

// The same with the car named model.
inline Career career_before(const std::string& game_dir, const std::string& model, uint32_t event) {
    const std::vector<CarTypeInfo> types = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const auto car = std::find_if(types.begin(), types.end(), [&](const CarTypeInfo& t) { return t.name == model; });
    if (car == types.end()) throw std::runtime_error("no car " + model);
    return career_before(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")), *car, event);
}

}  // namespace nfsu::test
