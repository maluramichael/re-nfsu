#include "scene/camera_jump.h"

#include <algorithm>
#include <cmath>
#include <optional>

#include "physics/ground.h"
#include "physics/track_collision.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

// tTables der Stufe, je zwei Punkte (x = Stufe 0 und 255), Daten 0x7062ec, 0x706304, 0x7062bc, 0x7062d4.
constexpr camera::CurvePoint kSpeedCurve[2] = {{0, 50.0f}, {255, 5.0f}};     // 0x7062fc
constexpr camera::CurvePoint kLookaheadCurve[2] = {{0, 4.0f}, {255, 0.5f}};  // 0x706314
constexpr camera::CurvePoint kHeightCurve[2] = {{0, 2.5f}, {255, 0.5f}};     // 0x7062cc
constexpr camera::CurvePoint kTimeCurve[2] = {{0, 2.5f}, {255, 0.5f}};       // 0x7062e4

constexpr float kGravity = 9.8f;              // 0x7000ac
constexpr float kDownforceScale = 0.3f;       // 0x6b7bf0
constexpr float kSamplesPerMeter = 1 / 3.0f;  // 0x6b7bec
constexpr float kSlowScale = 0.4f;            // 0x6b7ab0
constexpr float kSlowSeconds = 8.0f;          // 0x6b7a74
constexpr float kCooldown = 5.0f;             // 0x6b7a88
constexpr float kCrashLanding = 0.5f;         // 0x6b7ba4
constexpr float kCrashSwitch = 3.0f;          // 0x6b7ba8
constexpr float kLongFlight = 0.9f;           // 0x6cca18
constexpr float kHalf = 0.5f;                 // 0x6b7bb0
constexpr float kShortFlightWait = 5.0f;      // 0x6cc954
constexpr float kCrashImpulse = 30.0f;        // 0x6b72bc
constexpr float kCrashCamImpulse = 35.0f;     // 0x6b72b8
constexpr float kImpulseClamp = 50.0f;        // 0x6b72c0

float speed_of(const ChaseTarget& car) {
    return car.speed >= 0 ? car.speed : std::sqrt(dot(car.velocity, car.velocity));
}

float ground_below(const GroundSource* ground, Vec3 p, float fallback) {
    if (!ground) return fallback;
    GroundHit hit;
    if (ground->query(p, hit) && !hit.is_wall) return hit.height;
    return fallback;
}

// Sieht das Auge das Auto bei at? Keine Fläche dazwischen (auch keine Fahrbahndecke) und nicht steiler als 45 Grad:
// senkrecht darüber kippt der Blick.
bool sees(const TrackCollision* collision, Vec3 at, Vec3 eye) {
    const Vec3 d = at - eye;
    if (d.z > 0 && d.z * d.z > d.x * d.x + d.y * d.y) return false;
    SegmentHit hit;
    return !collision || !collision->sweep({at.x, at.y, at.z + 1.0f}, eye, polygon_kind::All, hit);
}

}  // namespace

float jump_speed_threshold(int level) {
    return camera::lookup_clamped(kSpeedCurve, 2, static_cast<float>(level));
}
float jump_lookahead(int level) {
    return camera::lookup_clamped(kLookaheadCurve, 2, static_cast<float>(level));
}
float jump_min_height(int level) {
    return camera::lookup_clamped(kHeightCurve, 2, static_cast<float>(level));
}
float jump_min_time(int level) {
    return camera::lookup_clamped(kTimeCurve, 2, static_cast<float>(level));
}

FlightPrediction predict_flight(const ChaseTarget& car, float lookahead, const GroundSource& ground) {
    FlightPrediction out;
    const float speed = speed_of(car);
    const float g = car.downforce * kDownforceScale * speed / (car.mass > 0 ? car.mass : 1.0f) + kGravity;

    // Mittel der vier Radunterseiten in der Welt (0x429d78..0x429dfb, Faktor 0.25 = 0x6cc90c).
    Vec3 start;
    for (const Vec3& w : car.wheel_bottoms)
        start = start + (car.position + car.forward * w.x + car.left * w.y + car.up * w.z) * 0.25f;

    const int n = camera::ftol(speed * kSamplesPerMeter * lookahead);
    // Eigene Annahme: Lücken im Kollisionsboden (module-collision.md) mit der zuletzt gefundenen Bodenhöhe
    // überbrücken. Im Spiel findet GroundQuery dort Boden; ohne Überbrückung meldete die Vorhersage 1000 m Höhe.
    float last_ground = ground_below(&ground, start, start.z);
    const float h0 = start.z - last_ground;
    float height_sum = h0 >= 0 ? h0 : 0.0f;
    out.max_height = height_sum;
    out.flight_time = 0;
    int samples = 1;
    for (int i = 1; i < n; ++i, ++samples) {
        const float t = static_cast<float>(i) * lookahead / static_cast<float>(n);
        const Vec3 p = {start.x + car.velocity.x * t, start.y + car.velocity.y * t,
                        start.z + (car.velocity.z - g * t * 0.5f) * t};
        last_ground = ground_below(&ground, p, last_ground);
        const float h = p.z - last_ground;
        if (h <= 0) break;  // param_4 = 1: Abbruch beim Aufsetzen
        height_sum += h;
        if (out.max_height <= h) out.max_height = h;
        if (out.flight_time <= t) out.flight_time = t;
    }
    out.mean_height = height_sum / static_cast<float>(samples);
    return out;
}

float JumpCamera::time_scale() const {
    return (mode_ != None && now_ < slow_until_) ? kSlowScale : 1.0f;
}

bool JumpCamera::start(Mode mode, const ChaseTarget& car, const GroundSource* ground, const TrackCollision* collision) {
    // 0x42da40: Stufe 0 schaltet ab, Sperre 5 s seit dem letzten Start dieses Modus.
    if (level_ == 0) return false;
    if (now_ - mode_started_[mode] < kCooldown) return false;
    if (mode == TakeOff) {
        const std::optional<JumpShot> shot =
            road_ ? find_jump_shot(road_(car.position, speed_of(car)), car, ground) : std::nullopt;
        if (!shot) return false;
        shot_ = *shot;
    } else {
        start_landing(shot_, car, ground);
    }
    mode_started_[mode] = now_;
    const CameraView view = jump_view(shot_, mode == Landing ? JumpPicture::Landing : JumpPicture::TakeOff, car);
    if (!sees(collision, car.position, view.eye)) return false;
    mode_ = mode;
    slow_until_ = now_ + kSlowSeconds;  // SlowMoStart(0.4, 8.0)
    view_ = view;
    return true;
}

bool JumpCamera::on_vehicle_impact(float impulse, const ChaseTarget& car, const GroundSource* ground,
                                   const TrackCollision* collision) {
    float m = impulse < kImpulseClamp ? impulse : kImpulseClamp;
    if (m >= kCrashImpulse && !crashed_) {
        crashed_ = true;
        crash_time_ = now_;
    }
    if (m < kCrashCamImpulse || mode_ == TakeOff || mode_ == Landing) return false;
    prediction_ = {};  // kein Flug vorhergesagt
    return start(TakeOff, car, ground, collision);
}

// 0x426930: does the car fly far enough for the camera?
void JumpCamera::check_flight(const ChaseTarget& car, const GroundSource& ground, const TrackCollision* collision) {
    if (mode_ != None || car.wheels_on_ground != 0 || car.wrong_way || level_ == 0) return;
    if (speed_of(car) <= jump_speed_threshold(level_)) return;
    prediction_ = predict_flight(car, jump_lookahead(level_), ground);
    const float wait = prediction_.flight_time >= kLongFlight ? kHalf * prediction_.flight_time : kShortFlightWait;
    flight_end_ = now_ + wait;
    if (jump_min_height(level_) < prediction_.max_height && jump_min_time(level_) < prediction_.flight_time)
        start(TakeOff, car, &ground, collision);
}

bool JumpCamera::update(const ChaseTarget& car, float dt, const GroundSource* ground, const TrackCollision* collision) {
    now_ += dt;
    ++frame_;
    bool ended = false;
    const int wheels = car.wheels_on_ground;

    // Ende der Sonderkamera (0x426c1e..0x426c65).
    if (mode_ == TakeOff || mode_ == Landing) {
        const bool done = crashed_ ? (wheels == 4 && now_ - crash_time_ > kCrashLanding) : wheels > 0;
        if (done) {
            mode_ = None;
            ended = true;
        }
    }
    // Crash-Zustand zurück (vermutet: nach dem Aufsetzen auf allen Rädern, Zeit wie das Kamera-Ende).
    if (crashed_ && wheels == 4 && now_ - crash_time_ > kCrashLanding && mode_ == None) crashed_ = false;

    if ((frame_ + 3) % 8 == 0 && ground) check_flight(car, *ground, collision);
    // 0x426e00: the car is falling and still above the place of the landing picture: that one moves up.
    if (mode_ == TakeOff && car.velocity.z < 0) shot_.landing.z = (std::max)(shot_.landing.z, car.position.z);

    // Wechsel in die Landeansicht (0x426e0e..0x4270d0).
    if (mode_ == TakeOff) {
        const bool switch_now = crashed_ ? (now_ - crash_time_ > kCrashSwitch) : (now_ > flight_end_);
        if (switch_now) {
            mode_ = None;
            if (!start(Landing, car, ground, collision)) ended = true;
        }
    }

    // Eigene Regel (#3993): verdeckt oder fast senkrecht darüber, dann zurück zur Verfolgerkamera.
    if (mode_ != None && !sees(collision, car.position, view_.eye)) {
        mode_ = None;
        ended = true;
    }
    if (mode_ != None) view_ = jump_view(shot_, mode_ == Landing ? JumpPicture::Landing : JumpPicture::TakeOff, car);
    return ended;
}

}  // namespace nfsu
