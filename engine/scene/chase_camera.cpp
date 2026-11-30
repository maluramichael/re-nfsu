#include "scene/chase_camera.h"

#include <cmath>

#include "physics/ground.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kAngle16ToRad = 2 * kPi / 65536.0f;  // 0x6cc980

// Blickkurve 0x705b20 -> Daten 0x705b10: (8 m/s, 0), (13 m/s, 1), außen geklemmt (0x583f20).
constexpr float kBlendStart = 8.0f;
constexpr float kBlendFull = 13.0f;
constexpr float kLevelSeconds = 2.0f;  // (now - cut) * 0.00025 / 2.0 (0x6cca38, 0x6b6e2c)
constexpr float kSmoothRate = 10.0f;   // 0x48afd0 legt Glätter mit 10.0 an; als Rate 1/s gedeutet (vermutet)
constexpr float kEyeClearance = 0.5f;  // vermutet

// FOV-Tabelle 0x6fbdf4, s16 je POV, 65536 = 360 Grad: 0, 1, 4 = 0x32dc (71.5 Grad), 2, 3 = 0x4000 (90 Grad).
constexpr int kFovTable[5] = {0x32dc, 0x32dc, 0x4000, 0x4000, 0x32dc};

bool is_chase(int pov) { return pov == 0 || pov == 1 || pov == 4; }

}  // namespace

ChaseTarget chase_target_of(const Vehicle& vehicle) {
    ChaseTarget t;
    t.position = vehicle.position();
    t.forward = vehicle.forward();
    t.left = vehicle.left();
    t.up = vehicle.up();
    t.velocity = vehicle.velocity();
    return t;
}

ChaseCamera::ChaseCamera(const CarInfo& car) : rows_(car.camera_rows) {}

CameraRow ChaseCamera::row_for(int pov) const {
    for (const CameraRow& r : rows_)
        if (r.pov == pov) return r;
    // Rückfall wie Fernkamera des RX7 (camera.md Abschnitt 4).
    CameraRow r;
    r.pov = static_cast<int16_t>(pov);
    r.distance = -5.8f;
    r.height = 1.7f;
    return r;
}

void ChaseCamera::set_pov(int pov) {
    if (pov < 0 || pov > 4) pov = 0;
    if (pov != pov_) {
        pov_ = pov;
        cut();
    }
}

void ChaseCamera::cycle_pov() {
    static const int order[5] = {0, 1, 4, 2, 3};
    int i = 0;
    while (i < 5 && order[i] != pov_) ++i;
    set_pov(order[(i + 1) % 5]);
}

void ChaseCamera::cut() {
    fresh_ = true;
    since_cut_ = 0;
}

void ChaseCamera::update(const ChaseTarget& t, float dt) {
    const CameraRow row = row_for(pov_);
    since_cut_ += dt;
    if (!is_chase(pov_)) {
        // Haube und Stoßstange: fest am Auto, Neigung aus aux.
        eye_ = t.position + t.forward * row.distance + t.left * row.lateral + t.up * row.height;
        const float pitch = -static_cast<float>(row.aux) * kAngle16ToRad;
        target_ = eye_ + t.forward * (10.0f * std::cos(pitch)) + t.up * (10.0f * std::sin(pitch));
        look_dir_ = t.forward;
        fresh_ = false;
        return;
    }

    // 0x48b530: Blick = Mischung aus Fahrzeugachse und Fahrtrichtung, Gewicht der Fahrtrichtung f².
    Vec3 dir = t.forward;
    const float speed = std::sqrt(dot(t.velocity, t.velocity));
    if (speed > 0.01f) {
        Vec3 vel = t.velocity * (1 / speed);
        if (dot(vel, t.forward) < 0) vel = vel * -1.0f;  // rückwärts: Richtung gespiegelt (camera_chase.md)
        float f = (speed - kBlendStart) / (kBlendFull - kBlendStart);
        f = f < 0 ? 0 : (f > 1 ? 1 : f);
        dir = vel * (f * f) + t.forward * (1 - f * f);
    }
    // Neigung wird nach einem Schnitt über 2 s auf null gezogen: danach blickt die Kamera waagrecht.
    float level = 1 - since_cut_ / kLevelSeconds;
    level = level < 0 ? 0 : (level > 1 ? 1 : level);
    dir.z *= level;
    dir = normalize(dir);

    if (fresh_) {
        look_dir_ = dir;
        fresh_ = false;
    } else {
        const float k = 1 - std::exp(-kSmoothRate * dt);
        look_dir_ = normalize(look_dir_ + (dir - look_dir_) * k);
    }

    // Auge: Richtung * Entfernung (negativ = hinten) + Höhe, seitlich über die waagrechte Linke.
    const Vec3 up = {0, 0, 1};
    const Vec3 side = normalize(cross(up, look_dir_));
    eye_ = t.position + look_dir_ * row.distance + up * row.height + side * row.lateral;
    // Ziel (camera_speed.md §1): z = d * tan(a) + h über dem Auto, a aus dem Neigungswort aux.
    const float a = static_cast<float>(row.aux) * kAngle16ToRad;
    target_ = t.position + up * (row.distance * std::tan(a) + row.height);

    if (ground_) {
        GroundHit hit;
        if (ground_->query({eye_.x, eye_.y, eye_.z + 2.0f}, hit) && !hit.is_wall && eye_.z < hit.height + kEyeClearance)
            eye_.z = hit.height + kEyeClearance;
    }
}

Mat4 ChaseCamera::view() const {
    Vec3 target = target_;
    const Vec3 d = target - eye_;
    if (dot(d, d) < 1e-6f) target = eye_ + look_dir_;
    return Mat4::look_at(eye_, target, {0, 0, 1});
}

float ChaseCamera::fov_y() const {
    const float horizontal = static_cast<float>(kFovTable[pov_ < 0 || pov_ > 4 ? 0 : pov_]) * kAngle16ToRad;
    return 2 * std::atan(std::tan(horizontal * 0.5f) * 0.75f);
}

}  // namespace nfsu
