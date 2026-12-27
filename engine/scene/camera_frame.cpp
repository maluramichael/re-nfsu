#include "scene/camera_frame.h"

#include <cmath>

#include "scene/camera_math.h"

namespace nfsu {
namespace {

// Blickkurve 0x705b20 -> 0x705b10: unter 8 m/s blickt die Kamera längs des Autos, ab 13 m/s längs der Fahrt.
constexpr camera::CurvePoint kLookBlend[2] = {{8.0f, 0.0f}, {13.0f, 1.0f}};
constexpr float kReverseFlip = -2.0f;  // 0x6ccc08

// 0x567370: Einheitsvektor, bei Länge 0 (1, 0, 0).
Vec3 normalize_or_x(Vec3 v) {
    const float l = std::sqrt(dot(v, v));
    if (l == 0) return {1, 0, 0};
    const float inv = 1.0f / l;
    return v * inv;
}

}  // namespace

CameraFrame CameraFrame::along(Vec3 look, Vec3 origin) {
    CameraFrame m;
    m.r0 = normalize_or_x(look);
    m.r1 = cross({0, 0, 1}, m.r0);  // nicht normiert, wie im Original
    m.r2 = cross(m.r0, m.r1);
    m.origin = origin;
    return m;
}

Vec3 travel_direction(const ChaseTarget& car) {
    const float speed = car.speed >= 0 ? car.speed : std::sqrt(dot(car.velocity, car.velocity));
    Vec3 v = car.velocity;
    const float along = dot(v, car.forward);
    if (along < 0) v = v + car.forward * (along * kReverseFlip);  // rückwärts: gespiegelt
    const float f = camera::lookup_clamped(kLookBlend, 2, speed);
    v = normalize_or_x(v);
    return v * f + car.forward * (1.0f - f);
}

}  // namespace nfsu
