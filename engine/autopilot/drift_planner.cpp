#include "autopilot/drift_planner.h"

#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "game/drift_scoring.h"
#include "game/racing_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kReplan = 0.2f;             // s zwischen zwei Entscheidungen
constexpr float kProbeStep = 1.0f / 60.0f;  // wie das Rennen (RaceSimulation::kStep)
constexpr int kHoldSteps = 24;              // 0,4 s die erste Eingabe
constexpr int kFollowSteps = 72;            // 1,2 s zurück zur Linie (bei 0,6 s fuhr er sich auf 1306 fest, Karte 3816)
constexpr float kMinPlanSpeed = 6.0f;       // m/s, darunter nur der Linie nach
constexpr float kMinSlip = 0.09f;           // rad, ab hier zählt die Wertung
constexpr float kSpinSlip = 1.25f;          // rad, darüber dreht sich das Auto
constexpr float kLineRoom = 8.0f;           // m neben der Linie ohne Abzug (with 3 m event 3 was lost, NFS-6391)
constexpr float kPointWeight = 0.02f;       // Wertungspunkte gegen die Abzüge für Lage und Richtung

float wrap_angle(float a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

}  // namespace

DriftPlanner::DriftPlanner(const Route& route, const TrackCollision& collision, const AiDriver& line, float max_speed,
                           const RaceSimulation& sim, bool score)
    : route_(route), collision_(collision), line_(line), max_speed_(max_speed), sim_(sim), score_(score) {}

VehicleControls DriftPlanner::follow(const Vehicle& car, float distance) const {
    const Vec3 p = car.position();
    const float speed = car.speed();
    Vec3 target;
    float heading = 0;
    line_.line_pose(distance + 9.0f + speed * 0.45f, target, heading);
    // Auf die Fahrtrichtung regeln, nicht auf die Blickrichtung: im Drift zeigt das Auto absichtlich daneben.
    const Vec3 v = car.velocity();
    const float course = speed > 3.0f ? sim::atan2(v.y, v.x) : car.heading();
    const float to = sim::atan2(target.y - p.y, target.x - p.x);
    VehicleControls c;
    c.steer = std::clamp(wrap_angle(to - course) * 2.0f + wrap_angle(course - car.heading()) * 0.8f, -1.0f, 1.0f);
    c.throttle = speed < max_speed_ ? 1.0f : 0.0f;
    return c;
}

float DriftPlanner::evaluate(Vehicle car, const Plan& first) const {
    std::vector<SphereContact> scratch;
    int contacts = 0;
    float score = 0;
    VehicleControls c;
    // Kopie der Wertung: sie läuft mit der Probefahrt weiter, das Original bleibt.
    DriftScoring points = *sim_.drift();
    const float banked = points.total();
    const float pending = points.current();
    const RacerStatus& me = sim_.race().racer(0);
    // From the place the race knows: tracks 1306 and 1308 cross over themselves, a global search finds the other level.
    RouteSample here = me.sample;
    RouteCursor cursor(here, car.position());
    float distance = here.distance;
    DriftFrame f;
    f.dt = kProbeStep;
    f.now = sim_.drift_clock();
    f.progress = me.progress;
    f.lap = (std::max)(me.max_lap, 0);
    f.top_speed = car.theoretical_top_speed();
    float last = distance;
    for (int i = 0; i < kHoldSteps + kFollowSteps; ++i) {
        if (i == 0) {
            c.steer = first.steer;
            c.throttle = first.throttle;
            c.brake = first.brake;
            c.handbrake = first.handbrake;
        } else if (i >= kHoldSteps && (i - kHoldSteps) % 6 == 0) {
            c = follow(car, here.distance);
        }
        car.step(c, kProbeStep);
        const float hit = resolve_track_contacts(collision_, car, scratch, contacts);
        here = cursor.update(route_, car.position());
        const float slip = std::fabs(car.slip_angle());
        const float speed = car.speed();
        if (score_) {
            f.progress += route_.wrap_distance(here.distance, last) / route_.length();
            last = here.distance;
            f.now += kProbeStep;
            f.speed = speed;
            f.forward_speed = car.forward_speed();
            f.slip = f.forward_speed < 1.0f ? 0.0f : car.slip_angle();
            f.yaw_rate = car.yaw_rate();
            f.impact = hit;
            f.wall = hit > 0;
            f.x = car.position().x;
            f.y = car.position().y;
            f.bonus_wheels = 0;
            for (int k = 0; k < 4; ++k) f.bonus_wheels += car.wheel(k).grounded && car.wheel(k).surface == 3;
            points.update(f);
        } else {
            if (hit > 1.0f) score -= 4.0f + hit;  // ab 5 verfällt die laufende Drift (0x43fbb0)
            if (car.forward_speed() > 8.0f && slip > kMinSlip && slip < kSpinSlip)
                score += speed * speed / 100.0f * slip * kProbeStep * 4.0f;
        }
        if (slip > kSpinSlip && speed > 3.0f) score -= 3.0f * kProbeStep;
        if (!car.grounded()) score -= 2.0f * kProbeStep;
        if (i % 12 == 11 || i + 1 == kHoldSteps + kFollowSteps) {
            score += std::clamp(route_.wrap_distance(here.distance, distance), -20.0f, 20.0f) * 0.12f;
            distance = here.distance;
            Vec3 line;
            float heading = 0;
            line_.line_pose(distance, line, heading);
            const float off = sim::hypot(car.position().x - line.x, car.position().y - line.y);
            score -= (std::max)(0.0f, off - kLineRoom) * 0.35f;
        }
    }
    // Gutgeschriebenes ganz, die laufende Drift zum Teil (sie kann noch verfallen).
    if (score_) score += (points.total() - banked + 0.6f * (points.current() - pending)) * kPointWeight;
    // Ende der Probefahrt: nicht quer oder rückwärts zur Strecke stehen.
    const Vec3 v = car.velocity();
    score += (v.x * here.tangent.x + v.y * here.tangent.y) * 0.08f;
    return score;
}

VehicleControls DriftPlanner::drive(const Vehicle& car, float dt) {
    hold_ -= dt;
    if (hold_ > 0) return current_;
    hold_ = kReplan - 0.001f;
    const float speed = car.speed();
    // Fast im Stand bewertet die Probefahrt alles gleich schlecht und bliebe bei Gas mit Handbremse stehen.
    const VehicleControls f = follow(car, sim_.race().racer(0).sample.distance);
    if (speed < kMinPlanSpeed) return current_ = f;
    Plan best{0, 1, 0, 0};
    float best_score = -1e30f;
    for (const float steer : {-1.0f, -0.5f, 0.0f, 0.5f, 1.0f}) {
        for (int pedal = 0; pedal < 3; ++pedal) {
            Plan plan{steer, 1, 0, 0};
            if (pedal == 1) plan.handbrake = 1;
            if (pedal == 2) plan.throttle = 0, plan.brake = speed > 12.0f ? 1.0f : 0.0f;
            const float score = evaluate(car, plan);
            if (score > best_score) best_score = score, best = plan;
        }
    }
    // Das Folgen der Linie als weitere Möglichkeit: auf der Geraden ruhiger als jede feste Eingabe.
    const Plan along{f.steer, f.throttle, 0, 0};
    if (evaluate(car, along) > best_score) best = along;
    current_ = VehicleControls{};
    current_.steer = best.steer;
    current_.throttle = best.throttle;
    current_.brake = best.brake;
    current_.handbrake = best.handbrake;
    return current_;
}

}  // namespace nfsu::autopilot
