#pragma once
// Slipstream: share of the drag a car loses behind others (car+0x47c, 0x426450 with 0x426300 for each other car).
#include <vector>

#include "core/math.h"

namespace nfsu {

constexpr float kSlipstreamMax = 0.9f;  // 0x6b7b54

// A car that others can follow.
struct SlipstreamSource {
    Vec3 position;  // centre of mass (car+0x60)
    Vec3 velocity;  // car+0x70
};

// 0x426300: slipstream of source at position, 0 .. 1. The wake is a cone of 18 degrees behind the direction of travel,
// strongest on the axis, and gets longer with the speed of the car in front (60 m at 150 m/s). Beyond 60 m nothing.
float slipstream_of(Vec3 position, const SlipstreamSource& source);

// 0x426450: sum over all sources except the one with index self, at most kSlipstreamMax.
float slipstream(size_t self, const std::vector<SlipstreamSource>& sources);

}  // namespace nfsu
