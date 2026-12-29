#pragma once
// What the bodies of cars and street props share: limits and damping of RigidBody (Speed.exe 1.4: 0x584cd0, 0x584e30,
// 0x585410, 0x585810) and the impulse of a contact (Contact::ResolveImpulse 0x46bae0).
#include <cmath>

#include "core/math.h"

namespace nfsu::rigid {

inline constexpr float kGravity = 9.8f;               // 0x7000ac (0x585810), 0x6ccce0 (0x477100)
inline constexpr float kImpulseClamp = 1000.0f;       // 0x6b5b4c
inline constexpr float kAngularImpulseClamp = 10.0f;  // 0x6b5b50
inline constexpr float kRestSpeed = 4.0f;             // 0x6b5b6c
inline constexpr float kRestSpin = 2.0f;              // 0x6b5b70
inline constexpr float kRestRise = 0.1f;              // 0x6b5b7c
inline constexpr float kRestFall = 10.0f;             // 0x6b5b80
inline constexpr float kRestDampLinear = 8.0f;        // 0x6b5b74
inline constexpr float kRestDampAngular = 2.0f;       // 0x6b5b78
inline constexpr float kMaxSpeed = 200.0f;            // 0x6f0904
inline constexpr float kMaxSpin = 250.0f;             // 0x6b5b88
inline constexpr float kVerticalScale = 0.25f;        // 0x6b7268, upward part on a car from a prop at a wall

inline float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

// A track polygon steeper than this (|normal z|) counts as a wall: 0x466500, 0x46c620, value 0x6cc7b8.
inline constexpr float kWallNormalZ = 0.1f;

// The larger value of the two bodies counts (0x46bae0).
struct ContactMaterial {
    float restitution = 0;
    float friction = 0;
};
inline constexpr ContactMaterial kCarMaterial{0.1f, 0.3f};  // 0x6cc7b8 (0x466900), 0x6cc7b4 (0x466910)

// How easily the two bodies of a contact move.
struct ContactMass {
    float terms = 0;         // sum of 1/m + n·((I⁻¹(r×n))×r) of both
    float max_inv_mass = 0;  // the largest 1/m
};

// Size of the impulse along the normal n without friction, for bodies that close in with `closing`.
[[nodiscard]] float normal_impulse(Vec3 n, Vec3 closing, ContactMass mass, ContactMaterial material);

// Impulse along the normal n and against the sliding, for bodies that close in with `closing` (dot(closing, n) < 0).
Vec3 contact_impulse(Vec3 n, Vec3 closing, ContactMass mass, ContactMaterial material);

// Makes the axes of a body (forward, left, up) square again after a step: forward keeps its direction, left gives way
// (eOrthonormalizeMatrix 0x40bd40). Cars (0x477dfe, 0x474c3a) and props (0x5974cd) do it last in the step, so the spin
// and the forces still come from the axes as the step turned them.
void make_square(Vec3 (&axis)[3]);

using Matrix3 = float[3][3];

inline Vec3 transform(const Matrix3& m, Vec3 v) {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

// Inverse as 0x565060 (adjugate by determinant).
void invert3(const float m[3][3], float out[3][3]);

}  // namespace nfsu::rigid
