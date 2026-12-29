// Online reputation after a race between games (engine/game/online_reputation.h) and in the career. The numbers follow
// from the rule of Speed.exe 1.4, 0x438b60, worked out by hand.
#include <vector>

#include "check.h"
#include "game/career.h"
#include "game/magazines.h"
#include "game/online_reputation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr bool kHome = true, kOut = false;

constexpr int kNoBonus = 1008, kBonusTrack = 1107;  // 1107 adds 0.4 to the factor

int after(const std::vector<ReputationEntry>& players, int laps = 1, int track = kNoBonus) {
    return reputation_after_race(players, 0, laps, track);
}

bool has_online_magazine(const Career& career, int number) {
    return career.has_magazine(kMagazineRaceSlots - 1 + 12 + number);
}

}  // namespace

NFSU_TEST(online_reputation_rule) {
    check(after({{1000, 1, kHome}, {2000, 2, kHome}}) == 1200, "the winner gets a tenth of what the others have");
    check(after({{1000, 1, kHome}, {2000, 2, kHome}}, 3) == 1220, "three laps count a tenth more");
    check(after({{1000, 1, kHome}, {2000, 2, kHome}}, 5) == 1340, "five laps 1.7 times");
    check(after({{1000, 1, kHome}, {2000, 2, kHome}}, 1, kBonusTrack) == 1280, "a bonus track pays more");
    check(after({{1000, 1, kHome}, {2000, 2, kHome}}, 3, kBonusTrack) == 1300, "added to the factor of the laps");
    check(after({{1000, 2, kHome}, {2000, 1, kHome}}, 1, kBonusTrack) == 900, "it does not change what a loser pays");
    check(after({{1000, 1, kHome}, {900000, 2, kHome}}) == 11000, "but at most 10000 points");
    check(after({{1000, 1, kHome}, {2000, 2, kOut}}) == 1200, "also when the others gave up");
    check(after({{1000, 1, kOut}, {2000, 2, kOut}}) == 1000, "nothing without reaching the finish");

    check(after({{1000, 2, kHome}, {2000, 1, kHome}}) == 900, "the loser of two pays a tenth");
    const ReputationEntry first{2000, 1, kHome}, other{2000, 4, kOut};
    check(after({{1000, 2, kHome}, first, other}) == 1000, "second of three pays nothing");
    check(after({{1000, 3, kHome}, first, other}) == 900, "third of three a tenth");
    check(after({{1000, 3, kHome}, first, other, other}) == 950, "third of four half of it");
    check(after({{1000, 4, kOut}, first, other, other}) == 900, "the fourth a tenth");
    check(after({{1000, 2, kOut}, {2000, 1, kOut}}) == 1000, "nobody pays if nobody has finished");
    check(after({{1000000, 2, kHome}, {2000, 1, kHome}}) == 980000, "at most 20000 points");

    check(after({{100, 2, kHome}, {2000, 1, kHome}}) == kLowestReputation, "never below 100");
    check(after({{kHighestReputation, 1, kHome}, {2000, 2, kHome}}) == kHighestReputation, "never above the highest");
    check(after({{1000, 0, kOut}, {2000, 0, kOut}}) == 1000, "no change without a place");
}

NFSU_TEST(online_reputation_magazines) {
    Career career(std::vector<CareerEvent>{});
    check(career.online_reputation() == kLowestReputation, "a new profile starts at the bottom");
    career.set_online_reputation(499);
    check(!has_online_magazine(career, 1), "no magazine for 499 points");
    career.set_online_reputation(1000);
    check(has_online_magazine(career, 1) && has_online_magazine(career, 2) && !has_online_magazine(career, 3),
          "two for 1000");
    Career loaded(std::vector<CareerEvent>{});
    check(loaded.load(career.save()) && loaded.online_reputation() == 1000 && has_online_magazine(loaded, 2),
          "both survive saving");
    career.set_online_reputation(200);
    check(has_online_magazine(career, 2), "losing points takes no magazine away");
    career.set_online_reputation(5000);
    check(has_online_magazine(career, 3) && has_online_magazine(career, 4), "all four for 5000");
    career.begin_prolog(1);
    check(career.online_reputation() == 5000 && !has_online_magazine(career, 1), "a new career starts without them");
    career.award_task_magazines();
    check(has_online_magazine(career, 1) && has_online_magazine(career, 4), "and gets them back at the hub");
}
