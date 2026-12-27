#pragma once
// The choices of the quick race. The original keeps one block per mode in the profile (0x4ab510: circuit 0x758980,
// sprint 0x7589a0, knockout 0x7589c0, free run 0x7589e0, several tracks 0x758a04, drag 0x758a88, drift 0x758ab4) with
// track, direction, laps, skill, traffic, catch-up and the byte that opens the mode. The options screen
// MU_QuickRaceOptions_PC.fng changes them (0x4b8e60), the start functions 0x4b49e0 to 0x4b59b0 read them.
#include <array>
#include <iosfwd>
#include <optional>
#include <vector>

namespace nfsu {

// Values of [0x777cc8].
enum class QuickRaceMode : int {
    Circuit = 0,
    Sprint = 1,
    LapKnockout = 2,
    FreeRun = 3,
    SeveralTracks = 4,  // a series of circuits and sprints, see docs/frontend/quick-race.md
    Drag = 5,
    Drift = 6
};
constexpr int kQuickRaceModes = 7;

struct QuickRaceOptions {
    int track = -1;         // +0x08, -1: none chosen yet
    bool reverse = false;   // +0x0c
    int laps = 2;           // +0x10, 1..10
    int skill = 1;          // +0x14, 0 easy, 1 medium, 2 hard
    int traffic = 1;        // +0x18, 0 none .. 3 heavy
    int races = 3;          // several tracks only (+0x20), 3..8
    bool unlocked = true;   // +0x1e: the mode is offered
    bool catch_up = false;  // +0x1f

    bool operator==(const QuickRaceOptions& o) const;
};

// Rows of the options screen in the order of the original.
enum class QuickRaceRow { Laps, Races, CatchUp, Traffic, Skill };
const std::vector<QuickRaceRow>& quick_race_rows(QuickRaceMode mode);
// Left and right on a row, the values wrap around (0x4b8560 to 0x4b86f0).
void step_quick_race_row(QuickRaceOptions& options, QuickRaceRow row, int step);

class QuickRaceSettings {
public:
    QuickRaceSettings();  // defaults of a new profile (0x4aa290 to 0x4aa49a, 0x4aa670)

    QuickRaceOptions& of(QuickRaceMode mode) { return blocks_[size_t(mode)]; }
    const QuickRaceOptions& of(QuickRaceMode mode) const { return blocks_[size_t(mode)]; }

    // One text line per mode that differs from the defaults, "quickrace mode track reverse laps skill traffic races
    // unlocked catch_up"; read takes what follows the word "quickrace". false: a value out of range.
    void write(std::ostream& out) const;
    bool read(std::istream& in);

private:
    std::array<QuickRaceOptions, size_t(kQuickRaceModes)> blocks_;
};

// One race of a series.
struct QuickRaceStage {
    int track = 0;
    bool reverse = false;
    int laps = 2;
};

}  // namespace nfsu
