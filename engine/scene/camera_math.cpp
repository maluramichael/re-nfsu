#include "scene/camera_math.h"

#include <cmath>

namespace nfsu::camera {
namespace {

// Oberflächentabelle 0x6ef2d0 (Schrittweite 0x94): +0x18 Frequenz, +0x1c Stärke des Fahrbahnrauschens,
// +0xd "von der Kamera übergangen". Gelesen aus dem Speicherabbild, in zwei Abbildern gleich.
struct SurfaceCameraInfo {
    float frequency;  // +0x18
    float amplitude;  // +0x1c
    bool ignored;     // +0xd
};
constexpr SurfaceCameraInfo kSurfaces[kSurfaceCount] = {
    {1.0f, 0.0f, false},     // 0 NONE
    {1.0f, 0.0f, false},     // 1 ROAD
    {1.0f, 0.0f, false},     // 2 ROAD_WET
    {1.0f, 0.0f, false},     // 3 ROAD_DRIFT
    {1.0f, 0.0f, false},     // 4 ROAD_SMOKE_1
    {1.0f, 0.0f, false},     // 5 ROAD_SMOKE_2
    {1.0f, 0.0f, false},     // 6 ROAD_SMOKE_3
    {1.0f, 0.0f, false},     // 7 ROAD_BRIDGE
    {1.0f, 0.05f, false},    // 8 DIRT
    {1.0f, 0.02f, false},    // 9 GRAVEL
    {1.0f, 0.02f, false},    // 10 ROUGH_ROAD
    {3.0f, 0.048f, false},   // 11 COBBLESTONE
    {3.0f, 0.048f, false},   // 12 STAIRS
    {1.0f, 0.01f, false},    // 13 PUDDLE
    {1.0f, 0.03f, false},    // 14 DEEP_WATER
    {1.0f, 0.05f, false},    // 15 GRASS
    {1.1f, 0.03f, false},    // 16 SIDEWALK
    {1.0f, 0.01f, false},    // 17 WOOD
    {1.0f, 0.01f, false},    // 18 PLASTIC
    {1.0f, 0.01f, true},     // 19 GLASS
    {1.0f, 0.01f, false},    // 20 SOLID_WALL
    {1.0f, 0.01f, true},     // 21 SEE_THROUGH_WALL
    {1.0f, 0.0f, true},      // 22 PLANT
    {1.0f, 0.0f, true},      // 23 POST
    {1.0f, 0.0f, true},      // 24 PILLAR
    {1.0f, 0.0f, true},      // 25 METAL_GRATE
    {1.0f, 0.0f, true},      // 26 METAL
    {1.0f, 0.0f, true},      // 27 CHAINLINK
    {1.0f, 0.0f, true},      // 28 CAR
};

// Gitterwerte 0x7009d8 (16 floats).
constexpr float kNoiseLattice[16] = {-0.5f, -0.2f, 0.5f, 0.2f, -0.4f, -0.1f, 0.2f, 0.5f,
                                     -0.2f, -0.5f, 0.4f, -0.3f, 0.3f, 0.0f, -0.2f, 0.1f};

float lattice(int i, int j) {
    const int h = (-5 * i * j - 3 * (i + 1) * (j + 1)) & 15;
    return kNoiseLattice[h];
}

// Float_Truncate 0x4387e0 mit der Korrektur des Aufrufers: Abrunden.
float floor_like_game(float v) {
    float t = static_cast<float>(ftol(v));
    if (v < t) t -= 1.0f;
    return t;
}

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

float surface_noise(int surface, float x, float y) {
    if (surface < 0 || surface >= kSurfaceCount) return 0;
    const SurfaceCameraInfo& s = kSurfaces[surface];
    const float fx = s.frequency * x;
    const float fy = s.frequency * y;
    const float gx = floor_like_game(fx);
    const float gy = floor_like_game(fy);
    const int i = ftol(gx);
    const int j = ftol(gy);
    const float u = fx - gx;
    const float w = fy - gy;
    const float v = lattice(i + 1, j + 1) * w * u + lattice(i, j + 1) * (1 - u) * w + lattice(i + 1, j) * (1 - w) * u +
                    lattice(i, j) * (1 - u) * (1 - w);
    return v * s.amplitude;
}

bool surface_blocks_camera(int surface) {
    if (surface < 0 || surface >= kSurfaceCount) return true;
    return !kSurfaces[surface].ignored;
}

}  // namespace nfsu::camera
