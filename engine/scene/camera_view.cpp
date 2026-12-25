#include "scene/camera_view.h"

#include "scene/camera_math.h"

namespace nfsu {

ProjectionAngles projection_angles(uint16_t fov, float width, float height) {
    const float aspect = (width > 0 ? height / width : 0.75f) * (1.1f / 0.909091f);
    const float f = static_cast<float>(fov);
    ProjectionAngles a;
    a.half_x = camera::ftol(1.1f * f * 0.5f);
    a.half_y = camera::ftol(f * aspect * 0.5f);
    return a;
}

Mat4 game_projection(uint16_t fov, float width, float height, float zn, float zf) {
    return projection_from_angles(projection_angles(fov, width, height), zn, zf);
}

Mat4 projection_from_angles(const ProjectionAngles& angles, float near_plane, float far_plane) {
    const float zn = near_plane, zf = far_plane;
    const ProjectionAngles& a = angles;
    Mat4 r;
    r.m[0][0] = 1.0f / camera::tan16(a.half_x);
    r.m[1][1] = 1.0f / camera::tan16(a.half_y);
    r.m[2][2] = zf / (zf - zn);
    r.m[2][3] = 1.0f;
    r.m[3][2] = -zn * zf / (zf - zn);
    return r;
}

float vertical_fov(uint16_t fov, float width, float height) {
    return 2.0f * static_cast<float>(projection_angles(fov, width, height).half_y) * camera::kAngle16ToRad;
}

}  // namespace nfsu
