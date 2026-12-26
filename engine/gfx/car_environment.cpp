#include "gfx/car_environment.h"

#include <stdexcept>

namespace nfsu {
namespace {

// D3DXMatrixLookAtLH mit Auge im Ursprung: x = oben x z, y = z x x (eigene Fassung, kein D3DX).
Mat4 look_lh(Vec3 forward, Vec3 up) {
    const Vec3 z = normalize(forward);
    const Vec3 x = normalize(cross(up, z));
    const Vec3 y = cross(z, x);
    Mat4 r = Mat4::identity();
    r.m[0][0] = x.x;
    r.m[1][0] = x.y;
    r.m[2][0] = x.z;
    r.m[0][1] = y.x;
    r.m[1][1] = y.y;
    r.m[2][1] = y.z;
    r.m[0][2] = z.x;
    r.m[1][2] = z.y;
    r.m[2][2] = z.z;
    return r;
}

}  // namespace

Mat4 CarEnvironment::face_view(int face, Vec3 eye, const Mat4& camera_view) {
    // D3D-Regeln je Seite (Blickrichtung, Oben) im Ansichtsraum; so trifft texCUBE(v) genau das Bild in Richtung v.
    static const Vec3 kForward[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    static const Vec3 kUp[6] = {{0, 1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {0, 1, 0}, {0, 1, 0}};
    Mat4 rotation = camera_view;
    rotation.m[3][0] = rotation.m[3][1] = rotation.m[3][2] = 0;
    Mat4 to_eye = Mat4::identity();
    to_eye.m[3][0] = -eye.x;
    to_eye.m[3][1] = -eye.y;
    to_eye.m[3][2] = -eye.z;
    return to_eye * rotation * look_lh(kForward[face], kUp[face]);
}

Mat4 CarEnvironment::face_projection() {
    return Mat4::perspective(3.14159265f * 0.5f, 1.0f, 0.5f, 3000.0f);
}

GfxCubeTexture* CarEnvironment::texture() const {
    return cube_.get();
}

}  // namespace nfsu
