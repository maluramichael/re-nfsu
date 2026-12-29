#pragma once
// What the anonymous match report (re/match_report.h of anvil) says about one race between games, collected on the
// host (docs/module-net.md "Match report"). It only collects: sending and the player's consent are with the app.
#include <optional>
#include <string>
#include <vector>

#include "netrace/net_game.h"
#include "re/match_report.h"

namespace nfsu::netrace {

class MatchLog {
public:
    // Every frame on the host, after NetGame::update. now in seconds, never goes back.
    void watch(const NetGame& game, double now);
    // The record, once per race. Empty: no race has been announced, or it is taken already.
    // complete: the result is final.
    [[nodiscard]] std::optional<re::match::Record> take(const std::string& version, bool complete);

private:
    void sample(const NetGame& game);

    re::match::Record record_;  // mode and players from the start of the race
    std::vector<int> pings_ms_;
    double next_sample_ = 0;
    bool lost_a_player_ = false;
    bool taken_ = false;
};

}  // namespace nfsu::netrace
