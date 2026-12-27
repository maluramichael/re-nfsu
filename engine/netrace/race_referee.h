#pragma once
// The host of a race between games decides the places from what the players report. The times are those of the
// players' own games, so it does not matter whose message arrives first (docs/module-net.md "The race").
#include <array>
#include <optional>
#include <vector>

#include "netrace/race_messages.h"

namespace nfsu::netrace {

struct RaceRules {
    int laps = 1;            // Race::lap_target
    bool knockout = false;   // the last of every lap is out
    bool by_points = false;  // drift
};

class RaceReferee {
public:
    RaceReferee(const RaceRules& rules, const std::vector<uint8_t>& players);

    void lap(uint8_t player, const LapReport& report);
    // The state of a car says how far its driver was at that time.
    void seen(uint8_t player, uint32_t race_time, int laps);
    // Only believed when it fits what the player reported before (Speed.exe 1.4, 0x43be30).
    void finish(uint8_t player, const PlayerResult& result);
    void left(uint8_t player, uint32_t race_time);
    // The host is gone and this game goes on alone with what the host said last.
    void adopt(uint8_t player, const PlayerResult& result);

    const RaceTable& table() const { return table_; }
    // true once after every change of the table.
    [[nodiscard]] bool take_change();

private:
    struct Driver {
        uint8_t player = 0;
        PlayerResult result;
        std::vector<uint32_t> laps;  // race time at the end of each lap
        uint32_t seen_at = 0;
        int seen_laps = 0;
    };

    Driver* find(uint8_t player);
    void judge();
    void knock_out(size_t lap);
    void give_places();

    RaceRules rules_;
    std::vector<Driver> drivers_;
    RaceTable table_;
    bool changed_ = true;
};

}  // namespace nfsu::netrace
