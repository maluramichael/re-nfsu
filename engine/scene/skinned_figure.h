#pragma once
// A person with bones as City draws it (CityView::figures). The model comes from the blocks of the city.
#include <cstdint>
#include <vector>

#include "core/math.h"

namespace nfsu {

struct SkinnedFigure {
    uint32_t model = 0;             // hash of the solid
    uint32_t reflection_model = 0;  // 0: not in the reflection on the road
    Mat4 world;
    Vec3 center;              // of the hip, relative to world: the figure may walk away from its place
    std::vector<Mat4> bones;  // skin_matrices of assets/skeleton.h
};

}  // namespace nfsu
