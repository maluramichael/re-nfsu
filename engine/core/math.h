#pragma once
#include <cmath>

namespace nfsu {

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

inline Vec3 operator+(Vec3 a, Vec3 b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline Vec3 operator-(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline Vec3 operator*(Vec3 a, float s) {
    return {a.x * s, a.y * s, a.z * s};
}
inline float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline Vec3 normalize(Vec3 v) {
    float l = std::sqrt(dot(v, v));
    return l > 0 ? v * (1.0f / l) : v;
}

// Zeilenvektor-Konvention wie Direct3D: v' = v * M, Translation in der letzten Zeile.
struct Box3 {
    Vec3 lo, hi;
};

struct Mat4 {
    float m[4][4] = {};

    static Mat4 identity() {
        Mat4 r;
        for (int i = 0; i < 4; ++i) r.m[i][i] = 1.0f;
        return r;
    }

    // Kamera für die Spielwelt. Die Welt ist rechtshändig (x vorn, y links, z oben; Kollision x/y eben),
    // der D3D-Ansichtsraum linkshändig. Deshalb x = vorn x up (rechts im Bild), y = x x vorn (oben) statt
    // D3DXMatrixLookAtLH (x = up x vorn), das das Bild links/rechts spiegelt (Beleg: SGN_SPEEDLIMIT45,
    // docs/module-world_render.md). Determinante -1: die Dreieckswicklung kehrt sich um; die Welt zeichnet
    // ohne Rückseiten-Culling (world*.efx), das Auto ebenso (setup_fixed_function).
    static Mat4 look_at(Vec3 eye, Vec3 target, Vec3 up) {
        Vec3 z = normalize(target - eye);
        Vec3 x = normalize(cross(z, up));
        Vec3 y = cross(x, z);
        Mat4 r = identity();
        r.m[0][0] = x.x;
        r.m[1][0] = x.y;
        r.m[2][0] = x.z;
        r.m[0][1] = y.x;
        r.m[1][1] = y.y;
        r.m[2][1] = y.z;
        r.m[0][2] = z.x;
        r.m[1][2] = z.y;
        r.m[2][2] = z.z;
        r.m[3][0] = -dot(x, eye);
        r.m[3][1] = -dot(y, eye);
        r.m[3][2] = -dot(z, eye);
        return r;
    }

    // Linkshändige Perspektive wie D3DXMatrixPerspectiveFovLH (Tiefe 0..1).
    static Mat4 perspective(float fov_y, float aspect, float zn, float zf) {
        float ys = 1.0f / std::tan(fov_y * 0.5f);
        Mat4 r;
        r.m[0][0] = ys / aspect;
        r.m[1][1] = ys;
        r.m[2][2] = zf / (zf - zn);
        r.m[2][3] = 1.0f;
        r.m[3][2] = -zn * zf / (zf - zn);
        return r;
    }
};

inline Mat4 operator*(const Mat4& a, const Mat4& b) {
    Mat4 r;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k) r.m[i][j] += a.m[i][k] * b.m[k][j];
    return r;
}

}  // namespace nfsu
