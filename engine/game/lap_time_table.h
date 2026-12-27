#pragma once
// How long the racing line takes from the finish line to a point of the lap, and from it the time gap between two
// racers for the race display. Speed.exe 1.4: 0x432e80 builds the table when the race is set up, 0x433340 reads it,
// 0x4353e0 is the gap. Only the display reads it, the race itself never does.
#include <array>

#include "assets/road_network.h"
#include "game/race.h"

namespace nfsu {

class LapTimeTable {
public:
    // Without a racing line on the track (drift) a lap counts as 180 s, as in the original (0x6ccd40).
    LapTimeTable();
    // line: performance class of the first player's car (RideInfo+0x424), 0 fastest to 3.
    LapTimeTable(const RoadNetwork& roads, const Race& race, int line);

    // Seconds for progress laps (RacerStatus::progress), 0 below the finish line of lap 0.
    double seconds(float progress) const;
    double lap_seconds() const { return lap_seconds_; }

private:
    static constexpr int kSlots = 256;
    void add_up();
    struct Slot {
        double rate = 0;  // laps per second
        double start = 0;
    };
    std::array<Slot, kSlots> slots_;
    double lap_seconds_ = 0;
};

// Seconds that racer is behind other, negative when ahead (0x4353e0 with the arguments racer, other).
// Two finished racers: the original subtracts the other way round there; its display is off by then, so here the
// sign stays the same.
double time_gap(const LapTimeTable& table, const RacerStatus& racer, const RacerStatus& other, double race_time);

}  // namespace nfsu
