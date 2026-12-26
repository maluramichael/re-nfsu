#pragma once
#include <cstdint>

namespace nfsu::car_model_detail {

// Schatten: Vertex wie world.efx (FVF XYZ | DIFFUSE | TEX1).
struct ShadowVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};

}  // namespace nfsu::car_model_detail
