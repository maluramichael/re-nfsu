#include "scene/camera_jump.h"

#include <algorithm>
#include <cmath>
#include <vector>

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
constexpr float kEyeLift = 1.0f;              // 0x42c6d0 Fall 0xf: Boden + 1
// Vermutet, siehe Kopf von camera_jump.h.
constexpr float kShotAhead = 53.0f;
constexpr float kShotSide = 8.0f;
constexpr float kEdgeInset = 2.0f;     // 0x6b7aac
constexpr float kRoadHalfMax = 12.0f;  // so weit wird quer zur Route nach der Wand gesucht (eigene Regel)
constexpr float kSightStep = 0.2f;     // s zwischen den geprüften Punkten des Flugs
constexpr float kShotSize = 30.0f;
constexpr float kFitScale = 0.25f;  // 0x6b6c94

float ground_below(const GroundSource* ground, Vec3 p, float fallback) {
    if (!ground) return fallback;
    GroundHit hit;
    if (ground->query(p, hit) && !hit.is_wall) return hit.height;
    return fallback;
}

struct ShotSite {
    const ChaseTarget& car;
    const GroundSource* ground;
    const TrackCollision* collision;
};

// Auge über dem Boden unter (to.x, to.y), in Schritten vom Auto aus verfolgt, damit Brücken und Tunnel der
// Fahrbahn folgen.
Vec3 eye_on_ground(const ShotSite& site, Vec3 to) {
    const Vec3 from = site.car.position;
    const Vec3 d = to - from;
    const int steps = 1 + static_cast<int>(std::sqrt(d.x * d.x + d.y * d.y) / 5.0f);
    float z = ground_below(site.ground, from, from.z);
    for (int i = 1; i <= steps; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(steps);
        z = ground_below(site.ground, {from.x + d.x * t, from.y + d.y * t, z + 1.0f}, z);
    }
    return {to.x, to.y, z + kEyeLift};
}

// Straßenrand: 2 m vor der Wand quer zur Route, ohne Wand kShotSide neben der Mitte.
Vec3 road_edge(const ShotSite& site, const RoadPoint& road, float side) {
    const Vec3 middle = eye_on_ground(site, road.center);
    const Vec3 reach = road.across * (side * kRoadHalfMax);
    float offset = kShotSide;
    SegmentHit hit;
    if (site.collision && site.collision->sweep(middle, middle + reach, polygon_kind::Solid, hit))
        offset = (std::max)(hit.t * kRoadHalfMax - kEdgeInset, 0.0f);
    return eye_on_ground(site, road.center + road.across * (side * offset));
}

// Kandidaten in der Reihenfolge der Wahl: Straßenränder, Straßenmitte, neben der Fahrtrichtung.
std::vector<Vec3> standpoints(const ShotSite& site, const RoadAhead& road_at) {
    const ChaseTarget& car = site.car;
    std::vector<Vec3> out;
    RoadPoint road;
    if (road_at) {
        for (const float ahead : {75.0f, 55.0f, 35.0f}) {
            if (!road_at(car.position, ahead, road)) continue;
            const float side = dot(car.velocity, road.across) >= 0 ? 1.0f : -1.0f;
            out.push_back(road_edge(site, road, side));
            out.push_back(road_edge(site, road, -side));
        }
        for (const float ahead : {35.0f, 20.0f})
            if (road_at(car.position, ahead, road)) out.push_back(eye_on_ground(site, road.center));
    }
    Vec3 dir = {car.velocity.x, car.velocity.y, 0};
    const float l = std::sqrt(dot(dir, dir));
    dir = l > 0.1f ? dir * (1.0f / l) : Vec3{car.forward.x, car.forward.y, 0};
    const Vec3 side = {-dir.y, dir.x, 0};
    for (const float s : {1.0f, -1.0f, 0.0f})
        out.push_back(eye_on_ground(site, car.position + dir * kShotAhead + side * (s * kShotSide)));
    return out;
}

// Sieht das Auge das Auto bei at? Keine Fläche dazwischen (auch keine Fahrbahndecke) und nicht steiler als 45 Grad:
// senkrecht darüber kippt der Blick.
bool sees(const TrackCollision* collision, Vec3 at, Vec3 eye) {
    const Vec3 d = at - eye;
    if (d.z > 0 && d.z * d.z > d.x * d.x + d.y * d.y) return false;
    SegmentHit hit;
    return !collision || !collision->sweep({at.x, at.y, at.z + 1.0f}, eye, polygon_kind::All, hit);
}

// Sieht das Auge das Auto jetzt und auf dem vorhergesagten Flug? Ab der ersten Wand im Flugweg fliegt das Auto
// anders als vorhergesagt, dort endet die Vorschau (die Prüfung je Bild gilt weiter).
bool sees_flight(const TrackCollision* collision, const ChaseTarget& car, float flight, Vec3 eye) {
    const int steps = 1 + static_cast<int>(flight / kSightStep);
    Vec3 last = car.position;
    for (int i = 0; i <= steps; ++i) {
        const float t = flight * static_cast<float>(i) / static_cast<float>(steps);
        Vec3 p = car.position + car.velocity * t;
        p.z -= kHalf * kGravity * t * t;
        const Vec3 up = {0, 0, 1};
        SegmentHit wall;
        if (collision && collision->sweep(last + up, p + up, polygon_kind::Wall, wall)) return true;
        if (!sees(collision, p, eye)) return false;
        last = p;
    }
    return true;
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
    const float speed = car.speed >= 0 ? car.speed : std::sqrt(dot(car.velocity, car.velocity));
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
    const Mode before = mode_;
    mode_ = mode;
    if (!place_shot(car, ground, collision)) {
        mode_ = before;
        return false;
    }
    mode_started_[mode] = now_;
    slow_until_ = now_ + kSlowSeconds;  // SlowMoStart(0.4, 8.0)
    aim(car);
    return true;
}

bool JumpCamera::place_shot(const ChaseTarget& car, const GroundSource* ground, const TrackCollision* collision) {
    // Auto jetzt und auf dem vorhergesagten Flug (beim Landeschuss die zweite Hälfte).
    const float flight = mode_ == Landing ? kHalf * prediction_.flight_time : prediction_.flight_time;
    const std::vector<Vec3> eyes = standpoints({car, ground, collision}, road_);
    const auto eye =
        std::find_if(eyes.begin(), eyes.end(), [&](const Vec3& e) { return sees_flight(collision, car, flight, e); });
    if (eye == eyes.end()) return false;
    view_.eye = *eye;
    view_.up = {0, 0, 1};
    view_.near_plane = 0.5f;  // 0x6b6cd0
    return true;
}

void JumpCamera::aim(const ChaseTarget& car) {
    view_.target = car.position;
    Vec3 d = view_.target - view_.eye;
    float dist = std::sqrt(dot(d, d));
    if (dist < 1.0f) dist = 1.0f;  // 0x485dd5: Abstand unter 1 als 1
    const int half = camera::atan2_16(dist, kFitScale * kShotSize);
    view_.fov = static_cast<uint16_t>(half * 2);
    if (dot(d, d) < 1e-6f) d = {1, 0, 0};
    view_.view = Mat4::look_at(view_.eye, view_.eye + d, view_.up);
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

    const float speed = car.speed >= 0 ? car.speed : std::sqrt(dot(car.velocity, car.velocity));
    if ((frame_ + 3) % 8 == 0 && mode_ == None && wheels == 0 && !car.wrong_way && level_ != 0 &&
        jump_speed_threshold(level_) < speed && ground) {
        prediction_ = predict_flight(car, jump_lookahead(level_), *ground);
        const float wait = prediction_.flight_time >= kLongFlight ? kHalf * prediction_.flight_time : kShortFlightWait;
        flight_end_ = now_ + wait;
        if (jump_min_height(level_) < prediction_.max_height && jump_min_time(level_) < prediction_.flight_time)
            start(TakeOff, car, ground, collision);
    }

    // Wechsel in die Landeansicht (0x426e0e..0x4270d0).
    if (mode_ == TakeOff) {
        const bool switch_now = crashed_ ? (now_ - crash_time_ > kCrashSwitch) : (now_ > flight_end_);
        if (switch_now) {
            mode_ = None;
            if (!start(Landing, car, ground, collision)) ended = true;
        }
    }

    // Eigene Regel (#3993): verdeckt oder fast senkrecht darüber, dann zurück zur Verfolgerkamera.
    if (mode_ != None && (hidden_ || !sees(collision, car.position, view_.eye))) {
        mode_ = None;
        ended = true;
    }
    hidden_ = false;
    if (mode_ != None) aim(car);
    return ended;
}

}  // namespace nfsu
