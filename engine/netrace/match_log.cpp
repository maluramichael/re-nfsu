#include "netrace/match_log.h"

#include <algorithm>
#include <cmath>

namespace nfsu::netrace {
namespace {

constexpr double kSampleEvery = 1.0;  // s between two samples of the ping

// One of the fixed words the server counts by.
const char* mode_of(const RacePlan& plan) {
    if (plan.mode == DriveMode::Drag) return "drag";
    if (plan.mode == DriveMode::Drift) return "drift";
    if (plan.knockout) return "knockout";
    return plan.sprint ? "sprint" : "circuit";
}

}  // namespace

void MatchLog::watch(const NetGame& game, double now) {
    const std::optional<RacePlan>& plan = game.plan();
    if (taken_ || !plan) return;
    if (record_.players == 0) {
        record_.mode = mode_of(*plan);
        record_.players = static_cast<int>(game.player_count());
    }
    lost_a_player_ = game.lost_a_player();
    record_.duration_seconds = static_cast<int>(std::lround(std::max(0.0, game.race_clock().value_or(0))));
    if (now < next_sample_) return;
    next_sample_ = now + kSampleEvery;
    sample(game);
}

void MatchLog::sample(const NetGame& game) {
    for (size_t i = 0; i < game.players().size(); ++i)
        if (const std::optional<double> ms = game.round_trip_ms(i))
            pings_ms_.push_back(static_cast<int>(std::lround(*ms)));
    // The counters of a player who has gone are gone with him, so the share is taken while everybody is there.
    if (game.player_count() != static_cast<size_t>(record_.players)) return;
    const net::Traffic t = game.traffic();
    if (t.received + t.lost > 0)
        record_.lost_percent =
            static_cast<int>(std::lround(100.0 * static_cast<double>(t.lost) / double(t.received + t.lost)));
}

std::optional<re::match::Record> MatchLog::take(const std::string& version, bool complete) {
    if (taken_ || record_.players == 0) return std::nullopt;
    taken_ = true;
    re::match::Record r = record_;
    r.game = "nfsu";
    r.version = version;
    r.ending = lost_a_player_ ? re::match::Ending::ConnectionLost
               : complete     ? re::match::Ending::Finished
                              : re::match::Ending::HostLeft;
    re::match::set_ping(r, pings_ms_);
    return r;
}

}  // namespace nfsu::netrace
