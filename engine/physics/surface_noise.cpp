#include "physics/surface_noise.h"

#include <cmath>
#include <cstdint>

namespace nfsu {
namespace {

struct Roughness {
    float frequency;
    float amplitude;
};

// Own coarse surface families. These are not the executable's noise columns;
// they only group the surfaces by how rough they feel (frequency in 1/m,
// amplitude in m).
constexpr Roughness kSmooth{0.0f, 0.0f};
constexpr Roughness kDirt{3.0f, 0.04f};    // surfaces 11, 12
constexpr Roughness kRough{1.5f, 0.04f};   // surfaces 8, 15
constexpr Roughness kMedium{1.5f, 0.02f};  // surfaces 9, 10, 14, 16
constexpr Roughness kLight{1.5f, 0.01f};   // surfaces 13, 17..21

// Own hash constants for the value-noise lattice.
constexpr uint32_t kHashX = 374761393u;
constexpr uint32_t kHashY = 668265263u;
constexpr uint32_t kHashMul = 1274126177u;
constexpr uint32_t kLatticeMask = 0xffffu;
constexpr float kLatticeSpan = 2.0f / 65535.0f;
constexpr float kLatticeHalf = 0.5f;

// Smooth surfaces (asphalt, concrete and the 22..28 group) are flat; the
// rough group gets small amplitudes by surface family.
Roughness roughness_of(int surface) {
    if (surface >= 0 && surface <= 7) return kSmooth;
    if (surface >= 22 && surface <= 28) return kSmooth;
    if (surface == 11 || surface == 12) return kDirt;
    if (surface == 8 || surface == 15) return kRough;
    if (surface == 9 || surface == 10 || surface == 14 || surface == 16) return kMedium;
    if (surface == 13 || (surface >= 17 && surface <= 21)) return kLight;
    return kSmooth;
}

float hash_value(int ix, int iy) {
    uint32_t h = static_cast<uint32_t>(ix) * kHashX + static_cast<uint32_t>(iy) * kHashY;
    h = (h ^ (h >> 13)) * kHashMul;
    h ^= h >> 16;
    return (static_cast<float>(h & kLatticeMask) * kLatticeSpan - 1.0f) * kLatticeHalf;
}

float fade(float t) {
    return t * t * (3.0f - 2.0f * t);
}

}  // namespace

float surface_noise(int surface, float x, float y) {
    const Roughness r = roughness_of(surface);
    if (r.amplitude == 0.0f) return 0.0f;
    const float fx = x * r.frequency;
    const float fy = y * r.frequency;
    const float flx = std::floor(fx);
    const float fly = std::floor(fy);
    const int ix = static_cast<int>(flx);
    const int iy = static_cast<int>(fly);
    const float tx = fade(fx - flx);
    const float ty = fade(fy - fly);
    const float v00 = hash_value(ix, iy);
    const float v10 = hash_value(ix + 1, iy);
    const float v01 = hash_value(ix, iy + 1);
    const float v11 = hash_value(ix + 1, iy + 1);
    const float a = v00 + (v10 - v00) * tx;
    const float b = v01 + (v11 - v01) * tx;
    return (a + (b - a) * ty) * r.amplitude;
}

}  // namespace nfsu
