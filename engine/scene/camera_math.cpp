#include "scene/camera_math.h"

#include <cmath>

namespace nfsu::camera {
namespace {

// Oberflächentabelle 0x6ef2d0 (Schrittweite 0x94), Byte +0xd "von der Kamera übergangen". Gelesen aus dem
// Speicherabbild, in zwei Abbildern gleich. Die Rauschspalten stehen in physics/surface_table.cpp.
constexpr bool kIgnored[kSurfaceCount] = {
    false,    // 0 NONE
    false,    // 1 ROAD
    false,    // 2 ROAD_WET
    false,    // 3 ROAD_DRIFT
    false,    // 4 ROAD_SMOKE_1
    false,    // 5 ROAD_SMOKE_2
    false,    // 6 ROAD_SMOKE_3
    false,    // 7 ROAD_BRIDGE
    false,   // 8 DIRT
    false,   // 9 GRAVEL
    false,   // 10 ROUGH_ROAD
    false,  // 11 COBBLESTONE
    false,  // 12 STAIRS
    false,   // 13 PUDDLE
    false,   // 14 DEEP_WATER
    false,   // 15 GRASS
    false,   // 16 SIDEWALK
    false,   // 17 WOOD
    false,   // 18 PLASTIC
    true,    // 19 GLASS
    false,   // 20 SOLID_WALL
    true,    // 21 SEE_THROUGH_WALL
    true,     // 22 PLANT
    true,     // 23 POST
    true,     // 24 PILLAR
    true,     // 25 METAL_GRATE
    true,     // 26 METAL
    true,     // 27 CHAINLINK
    true,     // 28 CAR
};

}  // namespace

float sin16(int angle) {
    const int a = angle & 0xffff;
    return std::sin(static_cast<float>(a) * kAngle16ToRad);
}

int16_t atan2_16(float x, float y) {
    // 0x564db0(param_1, param_2): Rückgabe 0 bei (x > 0, y = 0); 0x4000 bei (0, y > 0).
    const double a = std::atan2(static_cast<double>(y), static_cast<double>(x));
    const long v = std::lround(a * 65536.0 / (2.0 * 3.14159265358979323846));
    return static_cast<int16_t>(static_cast<uint16_t>(v & 0xffff));
}

float lookup_clamped(const CurvePoint* p, size_t n, float x) {
    if (n == 0) return 0;
    if (n == 1) return p[0].y;
    if (x <= p[0].x) return p[0].y;
    if (p[n - 1].x <= x) return p[n - 1].y;
    for (size_t i = 0; i + 1 < n; ++i) {
        if (p[i].x <= x && x < p[i + 1].x) {
            const float span = p[i + 1].x - p[i].x;
            if (std::fabs(span) <= 1e-6f) return (p[i + 1].y - p[i].y) * 0.5f + p[i].y;  // 0x6ccae0
            return (x - p[i].x) / span * (p[i + 1].y - p[i].y) + p[i].y;
        }
    }
    return p[0].y;
}

float lookup_zero_outside(const CurvePoint* p, size_t n, float x) {
    if (n == 0 || x < p[0].x || p[n - 1].x <= x) return 0;
    // 0x574b40: letzter Index i mit x >= p[i].x, gezählt bis zum ersten größeren Stützpunkt.
    size_t i = 0;
    while (i < n && !(x < p[i].x)) ++i;
    if (i > 0) --i;
    if (i + 1 >= n) return p[i].y;
    return (x - p[i].x) * ((p[i + 1].y - p[i].y) / (p[i + 1].x - p[i].x)) + p[i].y;
}

bool surface_blocks_camera(int surface) {
    if (surface < 0 || surface >= kSurfaceCount) return true;
    return !kIgnored[surface];
}

}  // namespace nfsu::camera
