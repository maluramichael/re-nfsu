#include "physics/rigid_body.h"

#include <algorithm>
#include <cmath>

namespace nfsu::rigid {
namespace {

constexpr float kMinDeltaV = 0.3f;          // 0x70009c
constexpr float kFullFrictionSpeed = 1.0f;  // 0x7000a8
constexpr float kNoFrictionSpeed = 1e-5f;   // 0x6ccb7c

}  // namespace

void make_square(Vec3 (&axis)[3]) {
    axis[0] = normalize(axis[0]);
    axis[2] = normalize(cross(axis[0], axis[1]));
    axis[1] = cross(axis[2], axis[0]);
}

float normal_impulse(Vec3 n, Vec3 closing, ContactMass mass, ContactMaterial material) {
    return std::max(-(1.0f + material.restitution) * dot(closing, n) / mass.terms, kMinDeltaV / mass.max_inv_mass);
}

Vec3 contact_impulse(Vec3 n, Vec3 closing, ContactMass mass, ContactMaterial material) {
    const Vec3 t = closing - n * dot(closing, n);
    const float j = normal_impulse(n, closing, mass, material);
    Vec3 impulse = n * j;
    const float vt = std::sqrt(dot(t, t));
    if (vt > kNoFrictionSpeed) {
        float jt = material.friction * j;
        if (vt < kFullFrictionSpeed) jt = jt / kFullFrictionSpeed * vt;
        impulse = impulse + t * (-1.0f / vt * jt);
    }
    return impulse;
}

void invert3(const float m[3][3], float out[3][3]) {
    const float c00 = m[1][1] * m[2][2] - m[2][1] * m[1][2];
    const float c01 = m[1][0] * m[2][2] - m[2][0] * m[1][2];
    const float c02 = m[1][0] * m[2][1] - m[2][0] * m[1][1];
    const float inv = 1.0f / (m[0][0] * c00 - m[0][1] * c01 + m[0][2] * c02);
    out[0][0] = c00 * inv;
    out[0][1] = -(m[0][1] * m[2][2] - m[2][1] * m[0][2]) * inv;
    out[0][2] = (m[0][1] * m[1][2] - m[1][1] * m[0][2]) * inv;
    out[1][0] = -c01 * inv;
    out[1][1] = (m[0][0] * m[2][2] - m[2][0] * m[0][2]) * inv;
    out[1][2] = -(m[0][0] * m[1][2] - m[1][0] * m[0][2]) * inv;
    out[2][0] = c02 * inv;
    out[2][1] = -(m[0][0] * m[2][1] - m[2][0] * m[0][1]) * inv;
    out[2][2] = (m[0][0] * m[1][1] - m[1][0] * m[0][1]) * inv;
}

}  // namespace nfsu::rigid
