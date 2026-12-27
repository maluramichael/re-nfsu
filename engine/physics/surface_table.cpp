#include "physics/surface_table.h"

namespace nfsu {
namespace {

// Speed.exe 1.4, 0x6ef2f0: 29 Zeilen zu 0x94 Byte, davon nur die drei Spalten, die die Radphysik liest.
constexpr SurfaceGrip kSurfaces[kSurfaceCount] = {
    {1, 1, 1},               // 0
    {1, 1, 1},               // 1
    {1, 1, 1},               // 2
    {1, 1, 1},               // 3
    {1, 1, 1},               // 4
    {1, 1, 1},               // 5
    {1, 1, 1},               // 6
    {1, 1, 1},               // 7
    {0.97f, 0.957875f, 1},   // 8
    {0.99f, 0.9813f, 1},     // 9
    {1, 1, 1.01f},           // 10
    {1, 1, 1.02f},           // 11
    {1, 1, 1.02f},           // 12
    {0.96f, 0.9513f, 1.1f},  // 13
    {0.96f, 0.948f, 1.5f},   // 14
    {0.96f, 0.948f, 1.05f},  // 15
    {1, 1, 1},               // 16
    {1, 1, 1},               // 17
    {1, 1, 1},               // 18
    {1, 1, 1},               // 19
    {1, 1, 1},               // 20
    {1, 1, 1},               // 21
    {0.99f, 0.981f, 1},      // 22
    {0.99f, 0.981f, 1},      // 23
    {0.99f, 0.981f, 1},      // 24
    {0.99f, 0.9813f, 1},     // 25
    {0.99f, 0.981f, 1},      // 26
    {0.99f, 0.981f, 1},      // 27
    {0.99f, 0.9813f, 1},     // 28
};
constexpr SurfaceGrip kAsphalt{};

// Table 0x6ef2d0 (stride 0x94): +0x18 frequency, +0x1c amplitude of the road noise. Read from the memory image, the
// same in two images.
struct SurfaceNoise {
    float frequency;
    float amplitude;
};
constexpr SurfaceNoise kNoise[kSurfaceCount] = {
    {1.0f, 0.0f},    // 0 NONE
    {1.0f, 0.0f},    // 1 ROAD
    {1.0f, 0.0f},    // 2 ROAD_WET
    {1.0f, 0.0f},    // 3 ROAD_DRIFT
    {1.0f, 0.0f},    // 4 ROAD_SMOKE_1
    {1.0f, 0.0f},    // 5 ROAD_SMOKE_2
    {1.0f, 0.0f},    // 6 ROAD_SMOKE_3
    {1.0f, 0.0f},    // 7 ROAD_BRIDGE
    {1.0f, 0.05f},   // 8 DIRT
    {1.0f, 0.02f},   // 9 GRAVEL
    {1.0f, 0.02f},   // 10 ROUGH_ROAD
    {3.0f, 0.048f},  // 11 COBBLESTONE
    {3.0f, 0.048f},  // 12 STAIRS
    {1.0f, 0.01f},   // 13 PUDDLE
    {1.0f, 0.03f},   // 14 DEEP_WATER
    {1.0f, 0.05f},   // 15 GRASS
    {1.1f, 0.03f},   // 16 SIDEWALK
    {1.0f, 0.01f},   // 17 WOOD
    {1.0f, 0.01f},   // 18 PLASTIC
    {1.0f, 0.01f},    // 19 GLASS
    {1.0f, 0.01f},   // 20 SOLID_WALL
    {1.0f, 0.01f},    // 21 SEE_THROUGH_WALL
    {1.0f, 0.0f},     // 22 PLANT
    {1.0f, 0.0f},     // 23 POST
    {1.0f, 0.0f},     // 24 PILLAR
    {1.0f, 0.0f},     // 25 METAL_GRATE
    {1.0f, 0.0f},     // 26 METAL
    {1.0f, 0.0f},     // 27 CHAINLINK
    {1.0f, 0.0f},     // 28 CAR
};

// Gitterwerte 0x7009d8 (16 floats).
constexpr float kNoiseLattice[16] = {-0.5f, -0.2f, 0.5f, 0.2f,  -0.4f, -0.1f, 0.2f,  0.5f,
                                     -0.2f, -0.5f, 0.4f, -0.3f, 0.3f,  0.0f,  -0.2f, 0.1f};

float lattice(int i, int j) {
    const int h = (-5 * i * j - 3 * (i + 1) * (j + 1)) & 15;
    return kNoiseLattice[h];
}

// Float_Truncate 0x4387e0 with the caller's correction: round down.
float floor_like_game(float v) {
    float t = static_cast<float>(static_cast<int>(v));
    if (v < t) t -= 1.0f;
    return t;
}

}  // namespace

const SurfaceGrip& surface_grip(int surface) {
    return surface >= 0 && surface < kSurfaceCount ? kSurfaces[surface] : kAsphalt;
}

float surface_noise(int surface, float x, float y) {
    if (surface < 0 || surface >= kSurfaceCount) return 0;
    const SurfaceNoise& s = kNoise[surface];
    const float fx = s.frequency * x;
    const float fy = s.frequency * y;
    const float gx = floor_like_game(fx);
    const float gy = floor_like_game(fy);
    const int i = static_cast<int>(gx);
    const int j = static_cast<int>(gy);
    const float u = fx - gx;
    const float w = fy - gy;
    const float v = lattice(i + 1, j + 1) * w * u + lattice(i, j + 1) * (1 - u) * w + lattice(i + 1, j) * (1 - w) * u +
                    lattice(i, j) * (1 - u) * (1 - w);
    return v * s.amplitude;
}

}  // namespace nfsu
