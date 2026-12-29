#include "game/online_reputation.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace nfsu {
namespace {

constexpr double kShareOfOthers = 0.1;  // the winner gets this much of what the others have
constexpr double kMostWon = 10000;
constexpr double kMostLost = 20000;

struct TrackBonus {
    int track;
    double bonus;
};

// What the winner's factor gets on top, by track number (Speed.exe 1.4, the switch in 0x438b60, values at 0x6cc9c0 to
// 0x6cc9e8). The original leaves it out in one race mode, by all signs drag (assumption), which has none of these
// tracks.
constexpr std::array<TrackBonus, 19> kTrackBonuses = {{
    {1001, 0.3}, {1002, 0.3}, {1003, 0.1}, {1004, 0.2}, {1005, 0.2}, {1103, 0.1}, {1104, 0.2},
    {1105, 0.2}, {1106, 0.2}, {1107, 0.4}, {1108, 0.1}, {1109, 0.1}, {1302, 0.1}, {1303, 0.1},
    {1304, 0.2}, {1305, 0.3}, {1306, 0.4}, {1307, 0.3}, {1308, 0.3},
}};

double track_bonus(int track) {
    const auto it =
        std::find_if(kTrackBonuses.begin(), kTrackBonuses.end(), [&](const TrackBonus& b) { return b.track == track; });
    return it == kTrackBonuses.end() ? 0.0 : it->bonus;
}

double lap_factor(int laps) {
    if (laps < 3) return 1.0;
    return laps == 3 ? 1.1 : 1.2 + (laps - 4) * 0.5;
}

// Share of the own points that a place costs.
double share_lost(int place, size_t players) {
    if (place == 2) return players == 2 ? 0.1 : 0.0;
    if (place == 3) return players == 3 ? 0.1 : 0.05;
    return 0.1;
}

}  // namespace

int reputation_after_race(const std::vector<ReputationEntry>& players, size_t own, int laps, int track) {
    const ReputationEntry& me = players.at(own);
    if (me.place < 1) return me.reputation;  // the host has not said anything yet
    double others = 0;
    bool other_finished = false;
    for (size_t i = 0; i < players.size(); ++i) {
        if (i == own) continue;
        others += players[i].reputation;
        other_finished = other_finished || players[i].finished;
    }
    double change = 0;
    if (me.place == 1) {
        if (!me.finished) return me.reputation;
        change = std::min(others * kShareOfOthers, kMostWon) * (lap_factor(laps) + track_bonus(track));
    } else {
        if (!other_finished) return me.reputation;
        change = -std::min(share_lost(me.place, players.size()) * me.reputation, kMostLost);
    }
    const auto after = static_cast<int>(std::lround(me.reputation + change));
    return std::clamp(after, kLowestReputation, kHighestReputation);
}

int reputation_magazines(int reputation) {
    constexpr std::array<int, 4> kNeeded = {500, 1000, 2500, 5000};
    return static_cast<int>(std::count_if(kNeeded.begin(), kNeeded.end(), [&](int n) { return reputation >= n; }));
}

}  // namespace nfsu
