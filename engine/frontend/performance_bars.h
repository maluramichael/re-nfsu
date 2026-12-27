#pragma once
// The bars for acceleration, top speed and handling (values: physics/car_performance.h). Rules after Speed.exe 1.4,
// read in words from the disassembly of an own copy (docs/module-garage.md, "Performance bars").
#include "frontend/feng_player.h"
#include "physics/car_performance.h"

namespace nfsu::frontend {

inline constexpr int kBarFields = 12;

// Fields of one bar on MU_PerformanceStats.fng (0x59f030).
struct BarFields {
    int bright = 0;  // BarN_Top_b1..12: the value
    int dim = 0;     // BarN_Bottom_b1..12 behind it
};
[[nodiscard]] BarFields bar_fields(float value);

void show_stat_fields(PackagePlayer& page, const CarPerformance& car);

// GarageMain.fng: the length of each bar (0x4aeee0). The markers beside them (0x4aef50) show what the parts looked at
// in the performance shop would give; nullptr hides them.
void show_garage_bars(PackagePlayer& garage, const CarPerformance& car, const CarPerformance* preview = nullptr);

}  // namespace nfsu::frontend
