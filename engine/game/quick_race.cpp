#include "game/quick_race.h"

#include <istream>
#include <ostream>
#include <tuple>

namespace nfsu {
namespace {

int wrap(int value, int step, int low, int high) {
    const int count = high - low + 1;
    return low + ((value - low + step) % count + count) % count;
}

bool in_range(int value, int low, int high) {
    return value >= low && value <= high;
}

auto fields(const QuickRaceOptions& o) {
    return std::tie(o.track, o.reverse, o.laps, o.skill, o.traffic, o.races, o.unlocked, o.catch_up);
}

constexpr int kMaxLaps = 10;
constexpr int kMinRaces = 3;
constexpr int kMaxRaces = 8;

}  // namespace

bool QuickRaceOptions::operator==(const QuickRaceOptions& o) const {
    return fields(*this) == fields(o);
}

const std::vector<QuickRaceRow>& quick_race_rows(QuickRaceMode mode) {
    using Row = QuickRaceRow;
    static const std::vector<QuickRaceRow> circuit = {Row::Laps, Row::CatchUp, Row::Traffic, Row::Skill};
    static const std::vector<QuickRaceRow> one_way = {Row::CatchUp, Row::Traffic, Row::Skill};
    static const std::vector<QuickRaceRow> free_run = {Row::Traffic};
    static const std::vector<QuickRaceRow> series = {Row::Laps, Row::Races, Row::CatchUp, Row::Traffic, Row::Skill};
    static const std::vector<QuickRaceRow> drag = {Row::Traffic, Row::Skill};
    static const std::vector<QuickRaceRow> drift = {Row::Laps, Row::Skill};
    switch (mode) {
        case QuickRaceMode::Circuit:
            return circuit;
        case QuickRaceMode::Sprint:
        case QuickRaceMode::LapKnockout:
            return one_way;
        case QuickRaceMode::FreeRun:
            return free_run;
        case QuickRaceMode::SeveralTracks:
            return series;
        case QuickRaceMode::Drag:
            return drag;
        case QuickRaceMode::Drift:
            return drift;
    }
    return circuit;
}

void step_quick_race_row(QuickRaceOptions& options, QuickRaceRow row, int step) {
    switch (row) {
        case QuickRaceRow::Laps:
            options.laps = wrap(options.laps, step, 1, kMaxLaps);
            break;
        case QuickRaceRow::Races:
            options.races = wrap(options.races, step, kMinRaces, kMaxRaces);
            break;
        case QuickRaceRow::CatchUp:
            options.catch_up = !options.catch_up;
            break;
        case QuickRaceRow::Traffic:
            options.traffic = wrap(options.traffic, step, 0, 3);
            break;
        case QuickRaceRow::Skill:
            options.skill = wrap(options.skill, step, 0, 2);
            break;
    }
}

QuickRaceSettings::QuickRaceSettings() {
    for (const QuickRaceMode m : {QuickRaceMode::Circuit, QuickRaceMode::Sprint, QuickRaceMode::LapKnockout,
                                  QuickRaceMode::SeveralTracks})  // the series: set by its start function 0x4b52a0
        of(m).catch_up = true;
    of(QuickRaceMode::LapKnockout).laps = 3;
    of(QuickRaceMode::Drag).laps = 1;
    of(QuickRaceMode::Drift).traffic = 0;
}

void QuickRaceSettings::write(std::ostream& out) const {
    const QuickRaceSettings defaults;
    for (size_t m = 0; m < blocks_.size(); ++m) {
        const QuickRaceOptions& o = blocks_[m];
        if (o == defaults.blocks_[m]) continue;
        out << "quickrace " << m << " " << o.track << " " << int(o.reverse) << " " << o.laps << " " << o.skill << " "
            << o.traffic << " " << o.races << " " << int(o.unlocked) << " " << int(o.catch_up) << "\n";
    }
}

bool QuickRaceSettings::read(std::istream& in) {
    int mode = 0, reverse = 0, unlocked = 0, catch_up = 0;
    QuickRaceOptions o;
    if (!(in >> mode >> o.track >> reverse >> o.laps >> o.skill >> o.traffic >> o.races >> unlocked >> catch_up))
        return false;
    if (!in_range(mode, 0, kQuickRaceModes - 1) || !in_range(reverse, 0, 1) || !in_range(o.laps, 1, kMaxLaps) ||
        !in_range(o.skill, 0, 2) || !in_range(o.traffic, 0, 3) || !in_range(o.races, kMinRaces, kMaxRaces) ||
        !in_range(unlocked, 0, 1) || !in_range(catch_up, 0, 1))
        return false;
    o.reverse = reverse != 0;
    o.unlocked = unlocked != 0;
    o.catch_up = catch_up != 0;
    blocks_[size_t(mode)] = o;
    return true;
}

}  // namespace nfsu
