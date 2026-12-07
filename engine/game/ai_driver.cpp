#include "game/ai_driver.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

float clamp(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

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
constexpr float kLineMaxShift =
    40.0f;  // m: Die Route schneidet Kurven um Parks bis rund 35 m ab (1001 bei 2100..2240 m)
constexpr float kAvoidSpread = 24.0f;  // m: so früh vor und so lange nach einer Zone wird schon verschoben

// Ausweichen vor Hindernissen (eigene Werte).
constexpr float kEvadeSight = 40.0f;   // m, mindestens so weit voraus
constexpr float kEvadeSeconds = 2.5f;  // so lange vor der Begegnung wird ausgewichen
constexpr float kEvadeMargin = 0.6f;   // m Luft neben dem Hindernis
constexpr float kEvadeRate = 10.0f;    // m/s, so schnell wandert die Ziellage
constexpr float kEvadeProbe = 8.0f;    // m zwischen den Prüfpunkten der Ausweichlage
constexpr float kCreepSpeed = 3.0f;    // m/s: an stehenden Hindernissen vorbeischieben statt ewig zu warten
constexpr float kEvadeSteps[] = {0.0f, 2.5f, -2.5f, 4.0f, -4.0f, 6.0f, -6.0f, 8.0f, -8.0f};

}  // namespace

AiDriver::AiDriver(const Route& route, AiSettings settings, const TrackData* track)
    : route_(route), settings_(settings) {
    if (track) build_avoidance(*track);
}

// Ausweichtabelle: Wo die Linie (mit Spur) eine Rücksetzzone (Typ 2/3, 0x427ed0) streift, die kleinste seitliche
// Verschiebung, mit der sie samt Rand frei ist. Die Route schneidet an Kreuzungen oft Ecken solcher Zonen, die im
// Spiel hinter Absperrungen liegen; ohne Kollision würde die KI dort ständig zurückgesetzt.
void AiDriver::build_avoidance(const TrackData& track) {
    const int selector = route_.reverse() ? 1 : 0;  // wie Race::test_wrong_way (I)
    std::vector<const TrackZone*> zones;
    for (const TrackZone& z : track.zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) && (z.selector == -1 || z.selector == selector)) {
            zones.push_back(&z);
            zones_.push_back(z);
        }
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
            if (!blocked(route_.smooth_at(d, settings_.lane_offset + float(k)))) {
                raw[i] = float(k);
                break;
            }
            if (!blocked(route_.smooth_at(d, settings_.lane_offset - float(k)))) {
                raw[i] = -float(k);
                break;
            }
        }
    }
    if (!any) return;
    // Früh hinüber und spät zurück: je Eintrag die betragsgrößte Verschiebung im Umkreis.
    const int spread = int(kAvoidSpread / kAvoidStep);
    avoid_.assign(n, 0.0f);
    for (int i = 0; i < int(n); ++i)
        for (int k = -spread; k <= spread; ++k) {
            int j = i + k;
            if (route_.closed())
                j = (j % int(n) + int(n)) % int(n);
            else if (j < 0 || j >= int(n))
                continue;
            if (std::fabs(raw[j]) > std::fabs(avoid_[i])) avoid_[i] = raw[j];
        }
}

void AiDriver::build_line(const std::function<bool(Vec3)>& free_at, const Visibility& reachable) {
    auto in_zone = [&](Vec3 p) {
        for (const TrackZone& z : zones_)
            if (z.contains(p.x, p.y)) return true;
        return false;
    };
    const size_t n = size_t(route_.length() / kAvoidStep) + 1;
    std::vector<float> line(n, 0.0f);
    float prev_shift = 0;
    Vec3 prev = route_.smooth_at(0, settings_.lane_offset).point;
    for (size_t i = 0; i < n; ++i) {
        const float d = float(i) * kAvoidStep;
        // Kandidaten nach Abstand zur vorigen Verschiebung, erst links, dann rechts, bis kLineMaxShift.
        bool found = false;
        for (int step = 0; step <= 2 * kLineMaxShift && !found; ++step) {
            for (const int sign : {1, -1}) {
                if (step == 0 && sign < 0) continue;
                const float shift = std::clamp(prev_shift + float(sign * step), -kLineMaxShift, kLineMaxShift);
                const Vec3 p = route_.smooth_at(d, settings_.lane_offset + shift).point;
                if (in_zone(p) || !free_at(p) || (i > 0 && !reachable(prev, p))) continue;
                line[i] = shift;
                prev_shift = shift;
                prev = p;
                found = true;
                break;
            }
        }
        // Sackgasse: Vom vorigen Punkt ist nichts erreichbar. Neu ansetzen an der freien Stelle, die der eigenen Spur
        // am nächsten liegt. Ohne das blieb die Linie auf einem Punkt ohne Boden, von dem aus nie wieder etwas
        // erreichbar ist, und lief Hunderte Meter neben der Straße weiter (TRACKB1008 rückwärts: 450 m bei +40 m bis
        // zum Start, die Autos fuhren nach LOS gegen die Wand, Karte 3508).
        for (int step = 0; step <= int(kLineMaxShift) && !found; ++step) {
            for (const int sign : {1, -1}) {
                if (step == 0 && sign < 0) continue;
                const float shift = float(sign * step);
                const Vec3 p = route_.smooth_at(d, settings_.lane_offset + shift).point;
                if (in_zone(p) || !free_at(p)) continue;
                line[i] = shift;
                prev_shift = shift;
                prev = p;
                found = true;
                break;
            }
        }
        if (!found) {  // nichts frei: Linie wie bisher, vorigen Punkt mitnehmen
            line[i] = prev_shift;
            prev = route_.smooth_at(d, settings_.lane_offset + prev_shift).point;
        }
    }
    avoid_ = std::move(line);
    line_built_ = true;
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
    evade_ = 0;
    evade_goal_ = 0;
}

// Eigene Regel: Hindernisse, denen sich das Auto nähert und die seine Linie schneiden. Die erste seitliche Lage ohne
// solches Hindernis und mit freier Straße wird angefahren; gibt es keine, bremst es auf die Strecke davor.
float AiDriver::avoid_obstacles(const VehicleState& car, const RouteSample& here, float speed, float dt) {
    float cap = settings_.max_speed;
    const float sight = std::max(kEvadeSight, speed * kEvadeSeconds);
    struct Block {
        float gap = 1e9f;  // frei bis hierher
        float speed = 0;
        bool found = false;
    };
    // Erstes Hindernis, das bei der Lage extra im Weg wäre.
    auto blocking = [&](float extra) {
        Block out;
        for (const RoadObstacle& o : *obstacles_) {
            if (std::fabs(o.height - car.position.z) > 5.0f) continue;
            const float distance = route_.wrap_distance(o.distance, here.distance);
            const float length = o.half_length + settings_.half_length;
            const float closing = speed - o.speed;
            if (distance < -length || distance > std::max(sight, closing * kEvadeSeconds)) continue;
            if (distance > length + 4.0f && closing <= 0.5f) continue;  // fährt vorneweg
            // Querlage bei der Begegnung (Querverkehr und Spurwechsel).
            const float until = closing > 1.0f ? std::min(3.0f, std::max(0.0f, distance - length) / closing) : 0.0f;
            const float there = o.lateral + o.lateral_speed * until;
            const float mine = settings_.lane_offset + avoid_offset(o.distance) + extra;
            const float room = o.half_width + settings_.half_width + kEvadeMargin;
            const bool in_line = std::fabs(there - mine) < room;
            // Kurz davor zählt auch, wo das Auto wirklich ist.
            const bool under_nose = distance < speed * 0.6f + length && std::fabs(there - here.lateral) < room &&
                                    std::fabs(mine - there) < std::fabs(mine - here.lateral);
            if (!in_line && !under_nose) continue;
            if (distance - length < out.gap) out = {distance - length, o.speed, true};
        }
        return out;
    };
    // Straße ohne Wand auf der Ausweichlage bis kurz hinter das Hindernis.
    auto open_road = [&](float extra, float reach) {
        if (!drivable_ || extra == 0.0f) return true;
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
        for (float x = kEvadeProbe; x <= reach; x += kEvadeProbe) {
            const float d = here.distance + x;
            Vec3 p = route_.smooth_at(d, settings_.lane_offset + avoid_offset(d) + extra).point;
            p.z = car.position.z;
            if (!drivable_(p)) return false;
        }
        return true;
    };

    const Block straight = blocking(0.0f);
    if (!straight.found) {
        // Zurück auf die Linie, sobald sie frei ist.
        evade_goal_ = 0;
    } else if (blocking(evade_goal_).found) {
        const float reach = std::clamp(straight.gap + 12.0f, 16.0f, 48.0f);
        bool found = false;
        float best = 0;
        for (const float extra : kEvadeSteps) {
            if (extra == 0.0f || blocking(extra).found || !open_road(extra, reach)) continue;
            // Möglichst nahe an der jetzigen Lage.
            if (!found || std::fabs(extra - evade_) < std::fabs(best - evade_)) best = extra, found = true;
        }
        if (found) evade_goal_ = best;
    }

    const Block ahead = blocking(evade_goal_);
    if (ahead.found) {
        const float room = std::max(0.0f, ahead.gap - 3.0f) * (ahead.speed < 0 ? 0.5f : 1.0f);
        const float other = std::max(0.0f, ahead.speed);
        cap = std::sqrt(other * other + 2.0f * 0.7f * settings_.brake_decel * room);
        if (std::fabs(ahead.speed) < 1.0f) cap = std::max(cap, kCreepSpeed);
    }
    const float step = kEvadeRate * dt;
    evade_ += std::clamp(evade_goal_ - evade_, -step, step);
    return cap;
}

// Höchste Geschwindigkeit, mit der man jetzt fahren darf, um alle Kurven bis zum Bremshorizont zu schaffen.
float AiDriver::corner_speed(float distance, float speed) const {
    const float horizon = std::min(kMaxHorizon, speed * speed / (2.0f * settings_.brake_decel) + 30.0f);
    float allowed = settings_.max_speed;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
    for (float x = 0; x <= horizon; x += kSampleStep) {
        const RouteSample a = route_.smooth_at(distance + x - kCurvatureWindow * 0.5f);
        const RouteSample b = route_.smooth_at(distance + x + kCurvatureWindow * 0.5f);
        const float turn =
            std::fabs(heading_delta(std::atan2(a.tangent.y, a.tangent.x), std::atan2(b.tangent.y, b.tangent.x)));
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
    const float from_line = std::fabs(here.lateral - settings_.lane_offset - avoid_offset(here.distance) - evade_);
    if (std::min(from_line, here.off_route) > settings_.lost_distance)
        lost_for_ += dt;
    else
        lost_for_ = 0;
    lost_ = lost_for_ >= settings_.lost_time;
    const float speed = car.forward_speed();

    // Lenken: Vorausschaupunkt auf der eigenen Spur.
    const float lookahead = settings_.lookahead_min + std::fabs(speed) * settings_.lookahead_time;
    // Ausweichen gilt für die ganze Strecke bis zum Zielpunkt, sonst schneidet das Auto die Zonenecke auf dem Weg
    // dorthin.
    const float aim = here.distance + lookahead;
    float shift = 0;
    if (line_built_) {
        shift = avoid_offset(aim);  // fahrbare Linie (build_line) ist schon stetig
    } else {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
        for (float x = here.distance; x <= aim; x += kAvoidStep) {
            const float o = avoid_offset(x);
            if (std::fabs(o) > std::fabs(shift)) shift = o;
        }
    }
    float cap = settings_.max_speed;
    if (obstacles_ && race_running) cap = avoid_obstacles(car, here, std::max(0.0f, speed), dt);
    target_ = visible_target(car, here.distance, settings_.lane_offset + shift + evade_, lookahead);
    const Vec3 fwd = normalize({car.forward.x, car.forward.y, 0.0f});
    const Vec3 to = {target_.x - car.position.x, target_.y - car.position.y, 0.0f};
    const float error = std::atan2(fwd.x * to.y - fwd.y * to.x, dot(fwd, to));  // > 0: Ziel gegen den Uhrzeigersinn

    DriveControls c;
    c.steer = clamp(error / settings_.full_steer_angle, -1.0f, 1.0f);

    target_speed_ = race_running ? std::min(cap, corner_speed(here.distance, std::fabs(speed))) : 0.0f;
    const float diff = target_speed_ - speed;
    c.throttle = clamp(diff * 0.5f, 0.0f, 1.0f);
    c.brake = diff < -0.5f ? clamp(-diff * 0.3f, 0.0f, 1.0f) : 0.0f;
    if (!race_running) c.brake = 1.0f;

    // Festgefahren: kaum Fahrt trotz Gas. Dann kurz rückwärts mit Gegenlenkung (ai_stuck.md: Rückwärts, keine
    // Rücksetzung).
    cooldown_left_ = std::max(0.0f, cooldown_left_ - dt);
    if (recover_left_ > 0) {
        recover_left_ -= dt;
        c.reverse = true;
        c.throttle = 0.6f;
        c.brake = 0;
        c.steer = recover_steer_;
        return c;
    }
    if (race_running && std::fabs(speed) < settings_.stuck_speed && c.throttle > 0.5f)
        stuck_for_ += dt;
    else
        stuck_for_ = 0;
    if (stuck_for_ > settings_.stuck_time && cooldown_left_ <= 0) {
        recover_left_ = settings_.recover_time;
        cooldown_left_ = settings_.recover_cooldown;
        recover_steer_ = -c.steer;  // rückwärts dreht dieselbe Lenkung den Kurs andersherum
        stuck_for_ = 0;
    }
    return c;
}

Vec3 AiDriver::visible_target(const VehicleState& car, float distance, float lateral, float lookahead) const {
    const Vec3 full = route_.smooth_at(distance + lookahead, lateral).point;
    if (!visible_) return full;
    // Die Route ist eben (z = 0): geprüft wird in Höhe des Autos.
    auto at_car_height = [&](Vec3 p) { return Vec3{p.x, p.y, car.position.z}; };
    if (visible_(car.position, at_car_height(full))) return full;
    for (const float f : {0.7f, 0.45f, 0.25f}) {
        const Vec3 p = route_.smooth_at(distance + lookahead * f, lateral).point;
        if (visible_(car.position, at_car_height(p))) return p;
    }
    for (const float side : {3.0f, -3.0f, 6.0f, -6.0f, 9.0f, -9.0f, 12.0f, -12.0f}) {
        for (const float f : {1.0f, 0.5f}) {
            const Vec3 p = route_.smooth_at(distance + lookahead * f, lateral + side).point;
            if (visible_(car.position, at_car_height(p))) return p;
        }
    }
    return full;
}

KinematicCar::KinematicCar(Vec3 position, float heading, Params params)
    : p_(params), pos_(position), heading_(heading) {}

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
    if (std::fabs(speed_) <= slow)
        speed_ = 0;
    else
        speed_ -= std::copysign(slow, speed_);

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
