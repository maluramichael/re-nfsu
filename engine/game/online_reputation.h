#pragma once
// Online reputation (Speed.exe 1.4, 0x438b60, called from 0x43d8c0): what a race between players does to the points of
// one of them. The original kept them on its server and worked the change out in the game; here they are part of the
// profile. docs/module-net.md "Online reputation".
#include <cstddef>
#include <vector>

namespace nfsu {

constexpr int kLowestReputation = 100;  // nobody falls below it. Assumption: a new player starts there too
constexpr int kHighestReputation = 99999999;

struct ReputationEntry {
    int reputation = kLowestReputation;  // before the race
    int place = 0;                       // from 1
    bool finished = false;
};

// Points of the player `own` after the race. laps: 1 for a sprint and a drag race.
// Not in it: 19 tracks pay up to 40 % more in the original, their list is only in the program.
[[nodiscard]] int reputation_after_race(const std::vector<ReputationEntry>& players, size_t own, int laps);

// MAGAZINE_TASK_13..16: as many of them as this reputation has earned (0x51b720).
[[nodiscard]] int reputation_magazines(int reputation);

}  // namespace nfsu
