#include "scene/camera_cubic_mover.h"

#include <cmath>
#include <vector>

#include "physics/track_collision.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

// Blickkurve 0x705b20 -> 0x705b10: unter 8 m/s blickt die Kamera längs des Autos, ab 13 m/s längs der Fahrt.
constexpr camera::CurvePoint kLookBlend[2] = {{8.0f, 0.0f}, {13.0f, 1.0f}};
constexpr float kReverseFlip = -2.0f;    // 0x6ccc08
constexpr float kLevelSeconds = 2.0f;    // 0x6b6e2c: Neigung des Blicks baut sich in der Luft über 2 s ab
constexpr float kCrashScale = 1.3f;      // 0x6b6eb0
constexpr float kHandoverLimit = 20.0f;  // 0x6b6e20
constexpr float kNearChase = 0.5f;       // 0x6cc7dc
constexpr float kNearPov3 = 0.4f;        // 0x6fbf1c
// Sichtfeld je Ansicht 0x6fbdf4 (u16): 71.5 Grad für 0, 1, 4, 90 Grad für 2, 3.
constexpr uint16_t kFovTable[6] = {0x32dc, 0x32dc, 0x4000, 0x4000, 0x32dc, 0};

// Wandprüfung 0x483b90 / 0x4838e0 / 0x441030.
constexpr float kSweepTrim = 0.01f;  // 0x6b6c80
constexpr float kSweepLift = 0.5f;   // eigene Regel, siehe clip_against_world
constexpr float kWallGap = 0.7f;     // 0x6b6c98 (Boden), 0x4838d0 -> 0x6b6c88 (Wände, vtable+0x2c)
constexpr float kCarGap = 0.7f;      // 0x6b6c84
constexpr int kPushPasses = 3;

// 0x567370: Einheitsvektor, bei Länge 0 (1, 0, 0).
Vec3 normalize_or_x(Vec3 v) {
    const float l = std::sqrt(dot(v, v));
    if (l == 0) return {1, 0, 0};
    const float inv = 1.0f / l;
    return v * inv;
}

Vec3 clamp_each(Vec3 v, Vec3 lo, Vec3 hi) {
    // 0x483430: erst nach unten (max mit lo), dann nach oben (min mit hi).
    auto c = [](float x, float l, float h) {
        if (!(l < x)) x = l;
        if (h < x) x = h;
        return x;
    };
    return {c(v.x, lo.x, hi.x), c(v.y, lo.y, hi.y), c(v.z, lo.z, hi.z)};
}

Vec3 mul_each(Vec3 a, Vec3 b) {
    return {a.x * b.x, a.y * b.y, a.z * b.z};
}

}  // namespace

CubicCameraMover::CubicCameraMover(const CarInfo& car) : rows_(car.camera_rows) {
    // ctor 0x48afd0: alle Achsen mit Endzeit 10.0 (0x6b6e24) und "jedes Bild neu legen" (+0x2e = 1).
    for (CubicAxis* a :
         {&fov_, &eye_.x, &eye_.y, &eye_.z, &target_.x, &target_.y, &target_.z, &look_.x, &look_.y, &look_.z}) {
        a->t_end = 10.0f;
        a->retarget_each_frame = true;
    }
    look_.set_value({1, 0, 0}, {});
    row_ = row_for(pov_);
}

CameraRow CubicCameraMover::row_for(int pov) const {
    // FindCameraRow 0x47d680; nicht gefunden: noch einmal mit Ansicht 0 (0x48bf55..0x48bf5b).
    for (const CameraRow& r : rows_)
        if (r.pov == pov) return r;
    for (const CameraRow& r : rows_)
        if (r.pov == 0) return r;
    CameraRow r;  // Datensatz ohne Zeilen: Fernansicht des RX7 (camera.md Abschnitt 4)
    r.distance = -5.8f;
    r.height = 1.7f;
    return r;
}

void CubicCameraMover::set_pov(int pov) {
    if (pov != pov_) pov_class_changed_ = pov_class_changed_ || (is_chase_pov(pov) != is_chase_pov(pov_));
    pov_ = pov;
}

void CubicCameraMover::restart(std::optional<CameraHandover> handover) {
    restart_ = true;
    handover_ = handover;
}

CubicCameraMover::Frame CubicCameraMover::set_desired(const CameraRow& row, const ChaseTarget& car, bool snap) {
    const bool chase = is_chase_pov(row.pov);
    const float speed = car.speed >= 0 ? car.speed : std::sqrt(dot(car.velocity, car.velocity));

    // --- 0x48b530: Ziel der Blickrichtung ---
    if (chase) {
        // Im Crash mit höchstens 2 Rädern am Boden bleibt die Richtung stehen (0x48b555..0x48b574).
        if (snap || !car.crashed || car.wheels_on_ground > 2) {
            Vec3 v = car.velocity;
            const float along = dot(v, car.forward);
            if (along < 0) v = v + car.forward * (along * kReverseFlip);  // rückwärts: gespiegelt
            const float f = camera::lookup_clamped(kLookBlend, 2, speed);
            v = normalize_or_x(v);
            Vec3 dir = v * f + car.forward * (1.0f - f);
            // Neigung: (Uhr - mover+0x4c) * 0.00025 / 2, abgezogen von 1, geklemmt 0..1.
            float level = 1.0f - (now_ - grounded_stamp_) / kLevelSeconds;
            if (!(level > 0)) level = 0;
            if (level > 1) level = 1;
            dir.z *= level;
            look_.set_target(dir);
            if (snap) look_.snap();
        }
    } else {
        look_.set_target(car.forward);
        look_.snap();
    }

    // --- 0x48b7a0: Kamerarahmen ---
    Frame m;
    if (chase) {
        m.r0 = normalize_or_x(look_.value());
        m.r2 = {0, 0, 1};
        m.r1 = cross(m.r2, m.r0);  // nicht normiert, wie im Original
        m.r2 = cross(m.r0, m.r1);
        m.origin = car.position;  // car+0x50
    } else {
        // 0x424ba0(car+0x90, car+0x60)
        m.r0 = car.forward;
        m.r1 = car.left;
        m.r2 = car.up;
        m.origin = car.position;
    }

    // Beschleunigung im Rahmen (0x40bc10 starre Umkehrung, dann 0x5ac443 Richtungstransformation).
    Vec3 a;
    if (use_acceleration_) {
        const Vec3 w = accel_.average();
        a = {dot(w, m.r0), dot(w, m.r1), dot(w, m.r2)};
    }

    // Mehr als ein Rad am Boden: Uhr merken, Fahrbahnrauschen auf die Neigung (0x48b95a..0x48b99a).
    float noise = 0;
    if (car.wheels_on_ground > 1) {
        grounded_stamp_ = now_;
        noise = camera::surface_noise(car.surface, car.position.x, car.position.y) * tuning_.noise_gain;
    }

    const float distance = row.distance;
    const float lateral = row.lateral;
    const float height = row.height;
    const int angle = static_cast<int>(static_cast<uint16_t>(camera::ftol(noise))) + static_cast<uint16_t>(row.aux);
    const float tan_a = camera::tan16(angle);

    float target_x, target_z;
    if (chase) {
        target_x = 0;
        target_z = tan_a * distance + height;
    } else {
        target_x = distance + 1.0f;
        target_z = height - tan_a;
    }

    Vec3 eye_offset = clamp_each(mul_each(a, tuning_.eye_accel_gain), tuning_.eye_offset_min, tuning_.eye_offset_max);
    Vec3 row_eye = {distance, lateral, height};
    if (car.crashed && car.wheels_on_ground < 3 && chase) row_eye = row_eye * kCrashScale;
    eye_.set_target(eye_offset + row_eye);

    Vec3 target_offset =
        clamp_each(mul_each(a, tuning_.target_accel_gain), tuning_.target_offset_min, tuning_.target_offset_max);
    target_.set_target({target_offset.x + target_x, target_offset.y, target_offset.z + target_z});

    const int pov_index = row.pov >= 0 && row.pov < 6 ? row.pov : 0;
    fov_.set_target(static_cast<float>(kFovTable[pov_index]));

    if (!chase || pov_class_changed_) {
        fov_.snap();
        eye_.snap();
        target_.snap();
    }
    return m;
}

void CubicCameraMover::clip_against_world(const ChaseTarget& car, const TrackCollision& collision, Vec3& eye) const {
    const Vec3 from = car.position;  // 0x483b90 mit ecx = 0: car+0x60
    // 0x441030 (Modus 1): erstes Polygon zwischen Auto und Auge, Auge davor um 0.01 zurück.
    // Eigene Regel: Der Strahl startet 0,5 m über dem Ursprung des Autos. Der liegt auf Fahrbahnhöhe, teils knapp
    // darunter; dann traf der Strahl sofort die Straße und das Auge klappte für ein Bild senkrecht über das Auto.
    const Vec3 start = from + Vec3{0, 0, kSweepLift};
    SegmentHit hit;
    const Vec3 span = eye - start;
    const float len = std::sqrt(dot(span, span));
    if (len > 0 && collision.sweep(start, eye, polygon_kind::All, hit)) {
        const float d = hit.t * len - kSweepTrim;
        eye = start + span * ((d > 0 ? d : 0) / len);
    }
    // 0x4838e0: bis zu 3 Durchgänge. Ein Polygon zählt, wenn das Auge senkrecht über seiner Fläche liegt
    // (PointInShaft 0x440200) und der Abstand zur Ebene in [0, 0.7) ist; geschoben wird um (0.7 - Abstand)
    // längs der Polygonnormale (+0x70), gemittelt über alle Treffer.
    std::vector<SphereContact> contacts;
    const auto& polygons = collision.data().polygons();
    for (int pass = 0; pass < kPushPasses; ++pass) {
        collision.sphere_contacts(eye, kWallGap, polygon_kind::All, contacts);
        Vec3 push;
        int n = 0;
        for (const SphereContact& c : contacts) {
            if (c.polygon >= polygons.size()) continue;
            const CollisionPolygon& p = polygons[c.polygon];
            if (!camera::surface_blocks_camera(p.surface)) continue;
            const float s = dot(p.normal, eye) - p.plane_d;
            if (!(s >= 0 && s < kWallGap)) continue;
            const Vec3 foot = eye - p.normal * s;  // Fußpunkt in der Ebene
            const Vec3 off = foot - c.point;       // 0, wenn der Fußpunkt in der Fläche liegt
            if (dot(off, off) > 1e-6f) continue;
            push = push + p.normal * (kWallGap - s);
            ++n;
        }
        if (n == 0) break;
        eye = eye + push * (1.0f / static_cast<float>(n));
    }
    // Mindestabstand zum Auto: sonst das Auge auf die Kugel um das Auto anheben (0x483c90..).
    const float r = car.half_extent + kCarGap;
    const Vec3 d = eye - from;
    const float horizontal = d.x * d.x + d.y * d.y;
    if (std::sqrt(horizontal + d.z * d.z) < r && r * r >= horizontal) eye.z = std::sqrt(r * r - horizontal) + from.z;
}

void CubicCameraMover::update(const ChaseTarget& car, float dt, const TrackCollision* collision) {
    now_ += dt;
    tuning_ = cubic_pov_tuning(pov_);
    accel_.record(car.acceleration);

    const bool snap_on_start = restart_;
    if (restart_) {
        // ctor: Uhrstempel und Richtung neu, dann SetDesired mit Sprung der Richtung.
        grounded_stamp_ = now_;
        accel_.clear();
        accel_.record(car.acceleration);
    }

    // Dauern setzen (0x48bdef..0x48be7a).
    fov_.duration = tuning_.fov_time;
    target_.set_duration(tuning_.target_time);
    look_.set_duration(tuning_.look_time);
    const bool crash_scale = car.crashed && car.wheels_on_ground < 3 && is_chase_pov(row_for(pov_).pov);
    eye_.set_duration(crash_scale ? tuning_.eye_time / kCrashScale : tuning_.eye_time);

    if (!snap_on_start) {
        // 0x593d40 für Sichtfeld, Auge, Blickpunkt, Richtung (0x48be8e..0x48bf38).
        fov_.step(dt);
        eye_.step(dt);
        target_.step(dt);
        look_.step(dt);
    }

    row_ = row_for(pov_);
    const bool chase = is_chase_pov(row_.pov);
    view_.near_plane = row_.pov == kPovBumper ? kNearPov3 : kNearChase;

    if (snap_on_start) pov_class_changed_ = false;
    Frame m = set_desired(row_, car, snap_on_start || pov_class_changed_);
    pov_class_changed_ = false;

    if (snap_on_start) {
        // ctor 0x48b1f7..0x48b2d0: Übernahme aus der vorigen Ansicht, sonst (oder ab 20 m) springen.
        bool snap_all = true;
        if (handover_) {
            const Vec3 o = m.origin;
            auto to_local = [&](Vec3 p) { return Vec3{dot(p - o, m.r0), dot(p - o, m.r1), dot(p - o, m.r2)}; };
            auto dir_local = [&](Vec3 v) { return Vec3{dot(v, m.r0), dot(v, m.r1), dot(v, m.r2)}; };
            fov_.value = handover_->fov;
            fov_.rate = 0;
            eye_.set_value(to_local(handover_->eye + handover_->eye_velocity * dt),
                           dir_local((handover_->eye_velocity - car.velocity) * tuning_.eye_time));
            target_.set_value(to_local(handover_->target + handover_->target_velocity * dt),
                              dir_local((handover_->target_velocity - car.velocity) * tuning_.target_time));
            const Vec3 gap = eye_.value() - eye_.target();
            snap_all = std::sqrt(dot(gap, gap)) > kHandoverLimit;
            for (CubicAxis* ax : {&fov_, &eye_.x, &eye_.y, &eye_.z, &target_.x, &target_.y, &target_.z})
                ax->state = ax->value != ax->target ? CubicAxis::Retarget : CubicAxis::Idle;
        }
        if (snap_all) {
            fov_.snap();
            eye_.snap();
            target_.snap();
        }
        restart_ = false;
        handover_.reset();
    }

    view_.fov = static_cast<uint16_t>(camera::ftol(fov_.value));

    // 0x48c04f..0x48c16c: Rückblick spiegelt x und y, Oben ist Welt-z (Verfolger) oder Auto-oben (fest).
    const float sign = look_back_ ? -1.0f : 1.0f;
    view_.up = chase ? Vec3{0, 0, 1} : car.up;
    const Vec3 e = eye_.value();
    const Vec3 t = target_.value();
    Vec3 eye = m.origin + m.r0 * (sign * e.x) + m.r1 * (sign * e.y) + m.r2 * e.z;
    const Vec3 target = m.origin + m.r0 * (sign * t.x) + m.r1 * (sign * t.y) + m.r2 * t.z;
    if (chase && collision) clip_against_world(car, *collision, eye);
    view_.eye = eye;
    view_.target = target;
    Vec3 look = target - eye;
    if (dot(look, look) < 1e-8f) look = m.r0;
    view_.view = Mat4::look_at(eye, eye + look, view_.up);
}

}  // namespace nfsu
