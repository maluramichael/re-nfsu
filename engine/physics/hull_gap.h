#pragma once
// How far two convex bodies are apart and where they come closest (Speed.exe 1.4: 0x471de0, 0x472950).
#include <cstddef>
#include <vector>

#include "core/math.h"

namespace nfsu {

struct HullGap {
    float distance = 0;  // 0 while they overlap
    Vec3 on_a, on_b;     // the closest points, without a meaning while they overlap
    // The corners that span them, as indices, some of them twice. While the two overlap: corners that already do.
    std::vector<size_t> corners_a, corners_b;
};

// a and b: the corners. Keep the coordinates small, for example relative to the centre of a.
[[nodiscard]] HullGap hull_gap(const std::vector<Vec3>& a, const std::vector<Vec3>& b);

}  // namespace nfsu
