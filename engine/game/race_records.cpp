#include "game/race_records.h"

#include <cmath>
#include <cstdio>
#include <istream>
#include <ostream>

#include "game/race_simulation.h"

namespace nfsu {
namespace {
constexpr size_t kMaxRows = 320;  // 0x4a9e70
}  // namespace

std::string format_record_time(int ticks) {
    char text[32];
    std::snprintf(text, sizeof(text), "%2d:%02d.%02d", ticks / kTicksPerSecond / 60, ticks / kTicksPerSecond % 60,
                  ticks % kTicksPerSecond * 100 / kTicksPerSecond);
    return text;
}

bool RaceRecords::add_time(int track, int laps, bool reverse, double best_lap_seconds) {
    const int ticks = int(std::lround(best_lap_seconds * kTicksPerSecond));
    if (ticks <= 0) return false;
    const Key key(track, reverse ? 1 : 0, laps);
    const auto it = rows_.find(key);
    if (it == rows_.end() ? rows_.size() >= kMaxRows : ticks >= it->second) return false;
    rows_[key] = ticks;
    return true;
}

bool RaceRecords::add_points(int track, int laps, bool reverse, float points) {
    if (points < 0) return false;
    const Key key(track, reverse ? 1 : 0, laps);
    const auto it = rows_.find(key);
    if (it == rows_.end() ? rows_.size() >= kMaxRows : points <= float(it->second)) return false;
    rows_[key] = int(std::lround(points));
    return true;
}

bool RaceRecords::add_race(const RaceSimulation& sim) {
    const Race& race = sim.race();
    const int track = sim.track_info().id, laps = race.lap_target();
    const bool reverse = race.config().reverse;
    if (const DriftScoring* drift = sim.drift()) return add_points(track, laps, reverse, drift->total());
    return add_time(track, laps, reverse, race.racer(0).best_lap);
}

std::optional<RaceRecord> RaceRecords::shown(int track, bool reverse) const {
    for (int laps = kMaxRecordLaps; laps >= 0; --laps) {
        const auto it = rows_.find(Key(track, reverse ? 1 : 0, laps));
        if (it != rows_.end()) return RaceRecord{laps, it->second};
    }
    return std::nullopt;
}

void RaceRecords::write(std::ostream& out) const {
    for (const auto& [key, value] : rows_)
        out << "record " << std::get<0>(key) << ' ' << std::get<2>(key) << ' ' << std::get<1>(key) << ' ' << value
            << "\n";
}

bool RaceRecords::read(std::istream& in) {
    int track = 0, laps = 0, reverse = 0, value = 0;
    if (!(in >> track >> laps >> reverse >> value) || laps < 0 || reverse < 0 || reverse > 1 || value < 0) return false;
    if (rows_.size() < kMaxRows) rows_[Key(track, reverse, laps)] = value;
    return true;
}

}  // namespace nfsu
