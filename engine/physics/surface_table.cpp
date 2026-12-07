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

}  // namespace

const SurfaceGrip& surface_grip(int surface) {
    return surface >= 0 && surface < kSurfaceCount ? kSurfaces[surface] : kAsphalt;
}

}  // namespace nfsu
