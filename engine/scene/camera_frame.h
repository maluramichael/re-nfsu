#pragma once
// The frame that follows the car, shared by the chase camera (0x48b530, 0x48b7a0) and the drag cameras (0x48cbd0,
// 0x48cd40).
#include "core/math.h"
#include "scene/camera_target.h"

namespace nfsu {

struct CameraFrame {
    Vec3 r0, r1, r2, origin;  // ahead, left, up (rows as in D3D) and where it stands

    // Upright: r0 along the look direction, r1 level.
    static CameraFrame along(Vec3 look, Vec3 origin);

    Vec3 to_world(Vec3 p) const { return origin + r0 * p.x + r1 * p.y + r2 * p.z; }
    Vec3 to_local(Vec3 p) const { return turned_in(p - origin); }
    Vec3 turned_in(Vec3 v) const { return {dot(v, r0), dot(v, r1), dot(v, r2)}; }  // a direction
};

// Where the camera looks: along the car when it is slow, along its way from 13 m/s on. Backwards is mirrored.
Vec3 travel_direction(const ChaseTarget& car);

}  // namespace nfsu
