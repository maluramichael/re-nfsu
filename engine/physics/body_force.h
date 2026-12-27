#pragma once
// Forces on the rigid body as Speed.exe adds them, shared by the full physics (vehicle.cpp) and the simple one
// (vehicle_mellow.cpp).
#include "core/math.h"
#include "physics/rigid_body.h"

namespace nfsu {

inline constexpr float kForceClamp = 1200.0f;  // 0x6b5b44: per force
inline constexpr float kTorqueClamp = 100.0f;  // 0x6b5b48: per torque

// RigidBody::AddClampedForceAt 0x584cd0: force and torque r x F, clamped to 1200 and 100 for each contribution.
inline void add_force_at(Vec3& force, Vec3& torque, Vec3 f, Vec3 r) {
    const float fl = rigid::length(f);
    if (fl > kForceClamp) f = f * (kForceClamp / fl);
    force = force + f;
    Vec3 t = cross(r, f);
    const float tl = rigid::length(t);
    if (tl > kTorqueClamp) t = t * (kTorqueClamp / tl);
    torque = torque + t;
}

}  // namespace nfsu
