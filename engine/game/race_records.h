#pragma once
// Best times of a profile. The original keeps one table of 320 rows per profile (0x7677b8, cleared for a new profile
// in 0x41cf40): track, laps, direction and one value. The value is the best lap in ticks of 1/4000 s, on open tracks
// (sprint, drag) that is the race time, and on drift tracks the points of the race. 0x4a9e70 writes it after every
// race, in the career as in the quick race, the track selection 0x4ba530 shows it. There is no separate time trial mode
// in the quick race of the original.
#include <iosfwd>
#include <map>
#include <optional>
#include <string>
#include <tuple>

namespace nfsu {

class RaceSimulation;

constexpr int kTicksPerSecond = 4000;  // 0x6cc9fc
constexpr int kMaxRecordLaps = 10;     // 0x4babd3: the menu looks at 0 to 10 laps

struct RaceRecord {
    int laps = 0;
    int value = 0;  // ticks, or points on drift tracks
};

// "mm:ss.hh" with a blank instead of a leading zero, hundredths cut off (0x586580, 0x586090). The original separates
// the parts with ' and " in some languages, here it is the English form everywhere.
std::string format_record_time(int ticks);

class RaceRecords {
public:
    // Both return true for a new record. A time of 0 (no lap finished) is none.
    bool add_time(int track, int laps, bool reverse, double best_lap_seconds);
    bool add_points(int track, int laps, bool reverse, float points);
    // The finished race of the player. false: no record.
    bool add_race(const RaceSimulation& sim);
    // The row the menu shows: the one with the most laps, not the fastest (0x4babe0).
    std::optional<RaceRecord> shown(int track, bool reverse) const;
    bool empty() const { return rows_.empty(); }

    // Text lines "record track laps reverse value" for the save game; read takes what follows the word "record".
    void write(std::ostream& out) const;
    bool read(std::istream& in);

private:
    using Key = std::tuple<int, int, int>;  // track, direction, laps
    std::map<Key, int> rows_;
};

}  // namespace nfsu
