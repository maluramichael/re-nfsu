#include "autopilot/road_planner.h"

#include <algorithm>
#include <cmath>

#include "game/ai_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kReplan = 0.25f;  // s zwischen zwei Entscheidungen
constexpr float kStep = RaceSimulation::kStep;
constexpr int kProbeSteps = 78;    // 1,3 s Vorausschau, bei hohem Tempo mehr
constexpr float kLineRoom = 5.0f;  // m neben der Linie ohne Abzug
constexpr float kLateralShare = 0.52f;
constexpr float kBrakeShare = 0.44f;
constexpr float kMaxSpeed = 95.0f;  // m/s
constexpr float kYawDamping = 0.25f;
constexpr float kSlipLift = 0.15f;  // rad Schwimmwinkel
constexpr float kCounterSlip = 0.35f;

}  // namespace

RoadPlanner::RoadPlanner(const RaceSimulation& sim, float grip) : sim_(sim) {
    const Route& route = sim.race().route();
    const Vehicle& car = *sim.racer(0).vehicle;
    closed_ = route.closed();
    const float from = route.project(car.position()).distance;
    line_ = build_ai_corridor(route, sim.collision(), sim.track().zones, car.position(), from);
    // Anteile an der gemessenen Quer- und Bremsbeschleunigung: so weit, dass das Auto die Linie hält (gemessen an den
    // Karriererennen). Mit Über-Auto kommt die Hälfte des zusätzlichen Griffs dazu.
    LineSettings limits = measure_line_settings(car.info(), 1.0f);
    const float extra = (0.5f + 0.5f * car.boost_grip()) * grip;
    limits.lateral_accel *= kLateralShare * extra;
    limits.brake_decel *= kBrakeShare * extra;
    limits.max_speed = kMaxSpeed;
    set_line_speeds(line_, limits);
    for (const TrackZone& z : sim.track().zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) &&
            (z.selector == -1 || z.selector == (sim.race().config().reverse ? 1 : 0)))
            zones_.push_back(z);
}

void RoadPlanner::reset() {
    const Vec3 p = sim_.racer(0).vehicle->position();
    float best = 1e30f;
    // Der nächste Punkt, bevorzugt kurz hinter oder vor der bisherigen Stelle.
    for (size_t i = 0; i < line_.points.size(); ++i) {
        const Vec3 d = line_.points[i].pos - p;
        const float along = std::fabs(float(int(i) - index_));
        const float cost = d.x * d.x + d.y * d.y + d.z * d.z * 4.0f + along * 0.5f;
        if (cost < best) best = cost, index_ = int(i);
    }
    hold_ = 0;
    reverse_for_ = 0;
    slow_for_ = 0;
    plan_ = Plan{};
}

bool RoadPlanner::in_reset_zone(Vec3 p) const {
    return std::any_of(zones_.begin(), zones_.end(), [&](const TrackZone& z) { return z.contains(p.x, p.y); });
}

VehicleControls RoadPlanner::controls(const Vehicle& car, int index, const Plan& plan) const {
    if (plan.reverse != 0) {
        VehicleControls c;
        c.brake = 1;  // mit Automatik: im Stand Rückwärtsgang, dann Gas
        c.steer = plan.reverse == 2 ? 0.0f : float(plan.reverse);
        return c;
    }
    VehicleControls c = follow_racing_line(line_, car, index, plan.offset, plan.pace, closed_);
    // Gegen das Aufschaukeln: Gierrate dämpfen, und bricht das Heck aus, vom Gas (das Über-Auto dreht sonst weg).
    c.steer = std::clamp(c.steer - car.yaw_rate() * kYawDamping, -1.0f, 1.0f);
    const float angle = car.speed() > 8.0f ? car.slip_angle() : 0.0f;
    const float slip = std::fabs(angle);
    // Dreht sich das Auto ein: gegenlenken und die Bremse lösen.
    if (slip > kCounterSlip) {
        c.steer = std::clamp(-angle * 2.5f, -1.0f, 1.0f);
        c.brake *= 0.3f;
    }
    if (slip > kSlipLift) c.throttle *= (std::max)(0.0f, 1.0f - (slip - kSlipLift) * 8.0f), c.nitrous = false;
    return c;
}

RoadPlanner::Result RoadPlanner::probe(Vehicle car, int index, const Plan& plan) const {
    std::vector<SphereContact> scratch;
    int contacts = 0;
    const Route& route = sim_.race().route();
    float impacts = 0, obstacle = 0, off_line = 0, travelled = 0;
    int at = index, hits = 0, airborne = 0;
    bool zone = false;
    const bool backwards = plan.reverse != 0;
    const int steps = std::max(kProbeSteps, std::min(150, int(car.speed() * 3.2f)));
    for (int i = 0; i < steps; ++i) {
        // Rückwärts nur das erste Stück, danach wieder der Linie nach.
        Plan now = plan;
        if (backwards && i >= steps * 2 / 3) now = Plan{0, 0.5f, 0};
        const VehicleControls c = controls(car, at, now);
        const Vec3 before = car.position();
        car.step(c, kStep);
        const float hit = resolve_wall_contacts(sim_.collision(), car, scratch, contacts);
        if (hit > 0.3f) impacts += hit, ++hits;
        const int next = nearest_line_point(line_, car.position(), at, closed_);
        int ahead = next - at;
        const int n = int(line_.points.size());
        if (closed_ && ahead < -n / 2) ahead += n;
        if (closed_ && ahead > n / 2) ahead -= n;
        at = next;
        const Vec3 moved = car.position() - before;
        const Vec3 f = car.forward();
        travelled += float(ahead) * 4.0f + (moved.x * f.x + moved.y * f.y) * 0.2f;
        if (!car.grounded()) ++airborne;
        if (i % 6 != 5) continue;
        zone = zone || in_reset_zone(car.position());
        const Vec3 d = line_.points[size_t(at)].pos - car.position();
        off_line += (std::max)(0.0f, std::hypot(d.x, d.y) - kLineRoom);
        // Verkehr und die anderen Rennautos, mit gleichem Tempo weitergedacht.
        const float t = float(i) * kStep;
        const RouteSample me = route.project(car.position());
        auto meet = [&](float distance, float lateral, float height, float half_length, float half_width) {
            if (std::fabs(height - car.position().z) > 4.0f) return;
            if (std::fabs(route.wrap_distance(distance, me.distance)) > half_length + 2.6f) return;
            if (std::fabs(lateral - me.lateral) < half_width + 1.2f) obstacle += 1.0f;
        };
        for (const RoadObstacle& o : sim_.obstacles())
            meet(o.distance + o.speed * t, o.lateral + o.lateral_speed * t, o.height, o.half_length, o.half_width);
        for (size_t k = 1; k < sim_.racer_count(); ++k) {
            const Vehicle& other = *sim_.racer(k).vehicle;
            const Vec3 p = other.position() + other.velocity() * t;
            const RouteSample s = route.project(p);
            meet(s.distance, s.lateral, p.z, 2.2f, 0.8f);
        }
    }
    Result r;
    r.score = travelled - 2.0f * impacts - 8.0f * float(hits > 0) - 12.0f * obstacle - 0.6f * off_line -
              (zone ? 200.0f : 0.0f) - float(airborne) * 0.2f;
    r.clean = hits == 0 && obstacle == 0 && off_line < 1.0f && !zone && !backwards;
    return r;
}

VehicleControls RoadPlanner::drive(float dt) {
    const Vehicle& car = *sim_.racer(0).vehicle;
    index_ = nearest_line_point(line_, car.position(), index_, closed_);
    slow_for_ = car.speed() < 3.0f ? slow_for_ + dt : 0.0f;
    hold_ -= dt;
    if (hold_ <= 0) {
        hold_ = kReplan - 0.001f;
        plan_ = Plan{};
        Result best = probe(car, index_, plan_);
        if (!best.clean) {
            std::vector<Plan> others = {{0, 0.75f, 0}, {-2, 1, 0},   {2, 1, 0},     {-2, 0.7f, 0}, {2, 0.7f, 0},
                                        {-4, 0.8f, 0}, {4, 0.8f, 0}, {0, 0.45f, 0}, {0, 1.2f, 0}};
            if (slow_for_ > 0.5f || car.forward_speed() < -1.0f)
                for (const int steer : {-1, 1, 2}) others.push_back({0, 1, steer});
            for (const Plan& plan : others) {
                const Result r = probe(car, index_, plan);
                if (r.score > best.score) best = r, plan_ = plan;
                if (r.clean) break;
            }
        }
        // Ein begonnenes Zurücksetzen nicht nach 0,25 s wieder abbrechen.
        if (plan_.reverse != 0) hold_ = 0.8f;
    }
    return controls(car, index_, plan_);
}

}  // namespace nfsu::autopilot
