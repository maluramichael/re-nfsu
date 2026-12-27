#include "game/online_reputation.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace nfsu {
namespace {

constexpr double kShareOfOthers = 0.1;  // the winner gets this much of what the others have
constexpr double kMostWon = 10000;
constexpr double kMostLost = 20000;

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

int reputation_after_race(const std::vector<ReputationEntry>& players, size_t own, int laps) {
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
        change = std::min(others * kShareOfOthers, kMostWon) * lap_factor(laps);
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
