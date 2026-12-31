#pragma once
// Which tip the loading page shows before a race (Speed.exe 1.4). Starting a race from the menu marks the tips that fit
// it (0x4df790 quick race, 0x4dfa10 career), the page then takes the marked one with the highest priority. Among equal
// ones the least shown wins, then the first row (0x4df710). The counters are never saved: they begin at 0 with the
// program.
#include <array>
#include <cstdint>

#include "assets/track_data.h"
#include "game/quick_race.h"

namespace nfsu::frontend {

// In the order of the rows at 0x6fa290. Seven rows are left out: three are never marked (none, controller,
// unlocks), three are marked after a race (0x4dfdc0), when no page chooses a tip (trade in, buy car, uniques). The one
// for the first race of the career (0x4dfd70) has no picture and shows nothing on the PC page.
enum class LoadingTip : uint8_t {
    Rankings,
    Reputation,
    Vinyl,
    Paint,
    CustomHud,
    Stability,
    Customize,
    NewModes,
    Drift,
    Drag,
    Samantha,
    Junkman,
    Knockout,
    Tournament,
    Nitrous,
};
constexpr size_t kLoadingTips = 15;

struct LoadingTipPage {
    const char* picture;   // in Global/DYNTEX.BIN
    uint32_t text;         // language hashes
    uint32_t second_text;  // 0 = one line
};
const LoadingTipPage& loading_tip_page(LoadingTip tip);

// What the player's career adds to the choice.
struct CareerTipFacts {
    int nitrous_level = 0;
    bool can_customize = false;  // event 5 is won
    bool has_rankings = false;   // event 6 is won
};

class LoadingTips {
public:
    void mark_for_quick_race(QuickRaceMode mode, int nitrous_level);
    void mark_for_career(const CareerEvent& event, const CareerTipFacts& facts);

    // The tip to show now, counted as shown. nullptr: none is marked.
    const LoadingTipPage* choose();

private:
    void mark(LoadingTip tip) { rows_[size_t(tip)].marked = true; }
    void mark_general();
    void mark_new_nitrous(int level, int& highest);

    struct Row {
        bool marked = false;
        int shown = 0;
    };
    std::array<Row, kLoadingTips> rows_{};
    int quick_race_nitrous_ = 0;  // highest level seen so far (0x78eaf8)
    int career_nitrous_ = 0;      // 0x78eafc
};

}  // namespace nfsu::frontend
