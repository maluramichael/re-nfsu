#include "game/ai_driver.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

// Kurswinkeldifferenz b - a in (-pi, pi].
float heading_delta(float a, float b) {
    const float pi = 3.14159265358979f;
    float d = std::fmod(b - a + pi, 2.0f * pi);
    if (d < 0) d += 2.0f * pi;
    return d - pi;
}

constexpr float kCurvatureWindow = 12.0f;  // m, über diese Länge wird die Richtungsänderung gemessen
constexpr float kSampleStep = 5.0f;        // m zwischen den Stichproben voraus
constexpr float kMaxHorizon = 220.0f;      // m
constexpr float kAvoidStep = 2.0f;         // m zwischen den Einträgen der Ausweichtabelle
constexpr float kAvoidMargin = 3.0f;       // m Abstand zu Rücksetzzonen (halbe Autobreite plus Spur)
constexpr int kAvoidMaxShift = 20;         // m größte seitliche Verschiebung (Routenknoten liegen bis 12 m in Zonen)
constexpr float kAvoidSpread = 24.0f;      // m: so früh vor und so lange nach einer Zone wird schon verschoben

}  // namespace

AiDriver::AiDriver(const Route& route, AiSettings settings, const TrackData* track) : route_(route), settings_(settings) {
    if (track) build_avoidance(*track);
}

// Ausweichtabelle: Wo die Linie (mit Spur) eine Rücksetzzone (Typ 2/3, 0x427ed0) streift, die kleinste seitliche
// Verschiebung, mit der sie samt Rand frei ist. Die Route schneidet an Kreuzungen oft Ecken solcher Zonen, die im
// Spiel hinter Absperrungen liegen; ohne Kollision würde die KI dort ständig zurückgesetzt.
void AiDriver::build_avoidance(const TrackData& track) {
    const int selector = route_.reverse() ? 1 : 0;  // wie Race::test_wrong_way (I)
    std::vector<const TrackZone*> zones;
    for (const TrackZone& z : track.zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) && (z.selector == -1 || z.selector == selector))
            zones.push_back(&z);
    if (zones.empty()) return;

    auto blocked = [&](const RouteSample& s) {
        const Vec3 side = lateral_axis(s.tangent) * kAvoidMargin;
        const Vec3 ahead = s.tangent * kAvoidMargin;
        const Vec3 probes[5] = {s.point, s.point + side, s.point - side, s.point + ahead, s.point - ahead};
        for (const TrackZone* z : zones)
            for (const Vec3& p : probes)
                if (z->contains(p.x, p.y)) return true;
        return false;
    };

    const size_t n = size_t(route_.length() / kAvoidStep) + 1;
    std::vector<float> raw(n, 0.0f);
    bool any = false;
    for (size_t i = 0; i < n; ++i) {
        const float d = float(i) * kAvoidStep;
        if (!blocked(route_.smooth_at(d, settings_.lane_offset))) continue;
        any = true;
        for (int k = 1; k <= kAvoidMaxShift; ++k) {
            if (!blocked(route_.smooth_at(d, settings_.lane_offset + float(k)))) { raw[i] = float(k); break; }
            if (!blocked(route_.smooth_at(d, settings_.lane_offset - float(k)))) { raw[i] = -float(k); break; }
        }
    }
    if (!any) return;
    // Früh hinüber und spät zurück: je Eintrag die betragsgrößte Verschiebung im Umkreis.
    const int spread = int(kAvoidSpread / kAvoidStep);
    avoid_.assign(n, 0.0f);
    for (int i = 0; i < int(n); ++i)
        for (int k = -spread; k <= spread; ++k) {
            int j = i + k;
            if (route_.closed()) j = (j % int(n) + int(n)) % int(n);
            else if (j < 0 || j >= int(n)) continue;
            if (std::fabs(raw[j]) > std::fabs(avoid_[i])) avoid_[i] = raw[j];
        }
}

float AiDriver::avoid_offset(float distance) const {
    if (avoid_.empty()) return 0.0f;
    const int n = int(avoid_.size());
    int i = int(std::floor(distance / kAvoidStep + 0.5f));
    i = route_.closed() ? (i % n + n) % n : (i < 0 ? 0 : (i >= n ? n - 1 : i));
    return avoid_[i];
}

void AiDriver::notify_reset() {
    cursor_.reset();
    stuck_for_ = 0;
    recover_left_ = 0;
    lost_ = false;
    lost_for_ = 0;
}

// Höchste Geschwindigkeit, mit der man jetzt fahren darf, um alle Kurven bis zum Bremshorizont zu schaffen.
float AiDriver::corner_speed(float distance, float speed) const {
    const float horizon = std::min(kMaxHorizon, speed * speed / (2.0f * settings_.brake_decel) + 30.0f);
    float allowed = settings_.max_speed;
    for (float x = 0; x <= horizon; x += kSampleStep) {
        const RouteSample a = route_.smooth_at(distance + x - kCurvatureWindow * 0.5f);
        const RouteSample b = route_.smooth_at(distance + x + kCurvatureWindow * 0.5f);
        const float turn = std::fabs(heading_delta(std::atan2(a.tangent.y, a.tangent.x), std::atan2(b.tangent.y, b.tangent.x)));
        const float curvature = turn / kCurvatureWindow;
        const float v_corner = curvature > 1e-4f ? std::sqrt(settings_.lateral_accel / curvature) : settings_.max_speed;
        allowed = std::min(allowed, std::sqrt(v_corner * v_corner + 2.0f * settings_.brake_decel * x));
    }
    return allowed;
}

DriveControls AiDriver::update(const VehicleState& car, float dt, bool race_running) {
    const RouteSample here = cursor_.update(route_, car.position);
    // Verloren: weit neben der Route und neben der eigenen Linie (Spur plus Ausweichen), und das eine Weile lang.
    // Nur die eigene Linie zu messen, würde direkt nach einem Reset auf einen Routenknoten in einer
    // Ausweichstrecke sofort wieder auslösen.
    const float from_line = std::fabs(here.lateral - settings_.lane_offset - avoid_offset(here.distance));
    if (std::min(from_line, here.off_route) > settings_.lost_distance) lost_for_ += dt;
    else lost_for_ = 0;
    lost_ = lost_for_ >= settings_.lost_time;
    const float speed = car.forward_speed();

    // Lenken: Vorausschaupunkt auf der eigenen Spur.
    const float lookahead = settings_.lookahead_min + std::fabs(speed) * settings_.lookahead_time;
    // Ausweichen gilt für die ganze Strecke bis zum Zielpunkt, sonst schneidet das Auto die Zonenecke auf dem Weg dorthin.
    const float aim = here.distance + lookahead;
    float shift = 0;
    for (float x = here.distance; x <= aim; x += kAvoidStep) {
        const float o = avoid_offset(x);
        if (std::fabs(o) > std::fabs(shift)) shift = o;
    }
    target_ = route_.smooth_at(aim, settings_.lane_offset + shift).point;
    const Vec3 fwd = normalize({car.forward.x, car.forward.y, 0.0f});
    const Vec3 to = {target_.x - car.position.x, target_.y - car.position.y, 0.0f};
    const float error = std::atan2(fwd.x * to.y - fwd.y * to.x, dot(fwd, to));  // > 0: Ziel gegen den Uhrzeigersinn

    DriveControls c;
    c.steer = clamp(error / settings_.full_steer_angle, -1.0f, 1.0f);

    target_speed_ = race_running ? corner_speed(here.distance, std::fabs(speed)) : 0.0f;
    const float diff = target_speed_ - speed;
    c.throttle = clamp(diff * 0.5f, 0.0f, 1.0f);
    c.brake = diff < -0.5f ? clamp(-diff * 0.3f, 0.0f, 1.0f) : 0.0f;
    if (!race_running) c.brake = 1.0f;

    // Festgefahren: kaum Fahrt trotz Gas. Dann kurz rückwärts mit Gegenlenkung (ai_stuck.md: Rückwärts, keine Rücksetzung).
    cooldown_left_ = std::max(0.0f, cooldown_left_ - dt);
    if (recover_left_ > 0) {
        recover_left_ -= dt;
        c.reverse = true;
        c.throttle = 0.6f;
        c.brake = 0;
        c.steer = recover_steer_;
        return c;
    }
    if (race_running && std::fabs(speed) < settings_.stuck_speed && c.throttle > 0.5f) stuck_for_ += dt;
    else stuck_for_ = 0;
    if (stuck_for_ > settings_.stuck_time && cooldown_left_ <= 0) {
        recover_left_ = settings_.recover_time;
        cooldown_left_ = settings_.recover_cooldown;
        recover_steer_ = -c.steer;  // rückwärts dreht dieselbe Lenkung den Kurs andersherum
        stuck_for_ = 0;
    }
    return c;
}

KinematicCar::KinematicCar(Vec3 position, float heading, Params params) : p_(params), pos_(position), heading_(heading) {}

void KinematicCar::place(Vec3 position, float heading) {
    pos_ = position;
    heading_ = heading;
    speed_ = 0;
}

void KinematicCar::step(const DriveControls& c, float dt) {
    const float drive = c.reverse ? -c.throttle * p_.reverse_accel : c.throttle * p_.accel;
    speed_ += drive * dt;
    // Bremse, Luftwiderstand und Rollwiderstand wirken gegen die Fahrt und kehren sie nie um.
    const float resist = c.brake * p_.brake + p_.drag * speed_ * speed_ + p_.roll;
    const float slow = resist * dt;
    if (std::fabs(speed_) <= slow) speed_ = 0;
    else speed_ -= std::copysign(slow, speed_);

    heading_ += speed_ / p_.wheelbase * std::tan(clamp(c.steer, -1.0f, 1.0f) * p_.max_wheel_angle) * dt;
    pos_.x += std::cos(heading_) * speed_ * dt;
    pos_.y += std::sin(heading_) * speed_ * dt;
}

VehicleState KinematicCar::state() const {
    VehicleState s;
    s.position = pos_;
    s.forward = {std::cos(heading_), std::sin(heading_), 0.0f};
    s.velocity = s.forward * speed_;
    return s;
}

}  // namespace nfsu
