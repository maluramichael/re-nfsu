#include "scene/rear_view.h"

#include "scene/camera_cubic_mover.h"
#include "scene/camera_view.h"

namespace nfsu {
namespace {

constexpr float kEyeHeight = 0.5f;  // [0x705b34], added to the view's y (down) at 0x485456
constexpr float kNear = 0.75f;      // [0x6b6cbc]
constexpr float kFar = 192.0f;      // [0x6b6cc0]

Vec3 row(const Mat4& m, int i) {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

}  // namespace

bool rear_view_shown(const RearViewState& s) {
    return s.option && !is_chase_pov(s.pov) && !s.look_back && !s.special_camera && !s.drift && !s.race_over;
}

Vec3 rear_view_eye(const Mat4& car) {
    return row(car, 3) + normalize(row(car, 2)) * kEyeHeight;
}

Mat4 rear_view_matrix(const Mat4& car) {
    const Vec3 eye = rear_view_eye(car);
    return Mat4::look_at(eye, eye - normalize(row(car, 0)), normalize(row(car, 2)));
}

Mat4 rear_view_projection() {
    ProjectionAngles a;
    a.half_x = kRearViewFov / 2;
    a.half_y = int(kRearViewFov * kRearViewHeight / kRearViewWidth / 2);
    return projection_from_angles(a, kNear, kFar);
}

}  // namespace nfsu
