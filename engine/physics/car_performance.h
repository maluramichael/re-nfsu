#pragma once
// The three bars the menus compare cars with: acceleration, top speed and handling, each 0.03 to 1. Rules after
// Speed.exe 1.4, read in words from the disassembly of an own copy (docs/module-garage.md, "Performance bars"):
//   acceleration 0x5802c0, top speed 0x5801b0, handling 0x580400, limits 0x581d30 (called by the loader 0x57c8b0).
#include <vector>

#include "physics/car_info.h"

namespace nfsu {

struct CarPerformance {
    float acceleration = 0;
    float top_speed = 0;
    float handling = 0;
};

// Smallest and largest value of one quantity over all tuner cars and their parts.
struct ValueRange {
    float low = 1000.0f;  // start values of the original (0x6f0d30 and following)
    float high = 0;

    void include(float value);
    float share(float value) const { return (value - low) / (high - low); }
};

struct PerformanceLimits {
    ValueRange stiffness;  // springs and stabilisers, 0x6f0d30
    ValueRange grip;       // tyres, 0x6f0d38
    ValueRange brakes;     // 0x6f0d40
    ValueRange mass;       // 0x6f0d48
    ValueRange nitrous;    // 0x6f0d50
};

// Every tuner car without parts and with the parts of level 1 to 3, there with the unique parts on top.
PerformanceLimits performance_limits(const std::vector<CarInfo>& cars);

CarPerformance car_performance(const CarInfo& stock, const UpgradeSpec& spec, const PerformanceLimits& limits);

}  // namespace nfsu
