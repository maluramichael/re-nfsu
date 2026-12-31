#include "autopilot/road_planner.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "autopilot/parallel.h"
#include "core/sim_math.h"
#include "core/xorshift.h"
#include "game/ai_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStep = RaceSimulation::kStep;
constexpr float kReplan = 0.2f;   // s zwischen zwei Entscheidungen
constexpr int kReplanSteps = 12;  // the same in physics steps
constexpr int kProbeSteps = 210;  // 3,5 s Vorausschau
constexpr int kPlaceSteps = 6;    // steps between two looks at the place of a probe run
// The improved way (NFS-6534): six pieces of 0.4 s, then the line. Measured on events 1, 2, 5, 7 and 47.
constexpr int kPieceSteps = 24;
constexpr size_t kPieces = 6;
constexpr int kRounds = 3;
constexpr size_t kTries = 24;        // ways per round
constexpr float kMostOffset = 9.0f;  // m beside the line
constexpr float kLeastPace = 0.3f, kMostPace = 2.2f;
constexpr float kStation = 5.0f;    // m zwischen zwei Linienpunkten (game/racing_line)
constexpr float kLineRoom = 5.0f;   // m neben der Linie ohne Abzug
constexpr float kMaxSpeed = 95.0f;  // m/s
constexpr float kBrakeShare = 0.8f;
// Fahrweise je Wiederholung: Anteil an der Querbeschleunigung des Serienautos für das Linientempo und Tempo, mit dem
// die Probefahrt nach der Wahl weiterfährt (gemessen an den Zeitfahrten 7, 15, 26 und 47, docs/durchspielen.md).
struct Style {
    float lateral, tail;
};
constexpr Style kStyles[] = {{1.0f, 1.0f}, {1.6f, 1.2f}, {1.3f, 1.2f}, {1.6f, 1.0f},
                             {2.3f, 1.0f}, {1.3f, 1.0f}, {3.0f, 1.0f}, {0.8f, 1.0f}};
constexpr float kYawDamping = 0.25f;
constexpr float kSlipLift = 0.15f;  // rad Schwimmwinkel
constexpr float kCounterSlip = 0.35f;
constexpr float kLost = 500.0f;         // penalty of a probe that ends in a reset zone or falls out of the world
constexpr int kBackOffSteps = 96;       // 1.6 s, a rolling car has to stop first
constexpr float kReverseBelow = 10.0f;  // m/s, faster than a car rolls after a reset (0x427c50: 8 m/s)

}  // namespace

RoadPlanner::RoadPlanner(const RaceSimulation& sim, int attempt) : sim_(sim) {
    const Style style = kStyles[size_t(attempt) % (sizeof(kStyles) / sizeof(kStyles[0]))];
    tail_ = style.tail;
    random_ = 0x1234567u + uint32_t(attempt);
    const Route& route = sim.race().route();
    const Vehicle& car = *sim.racer(0).vehicle;
    closed_ = route.closed();
    const float from = route.project(car.position()).distance;
    line_ = build_ai_corridor(route, sim.collision(), sim.track().zones, car.position(), from);
    // Anteile an der Quer- und Bremsbeschleunigung des Serienautos (ohne Über-Auto gemessen: mit ihm dreht sich der
    // Messwagen und die Werte taugen nichts). Die Probefahrten greifen darüber und darunter.
    LineSettings limits = measure_line_settings(car.info(), 1.0f);
    limits.lateral_accel *= style.lateral;
    limits.brake_decel *= kBrakeShare;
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
    slow_for_ = 0;
    plan_ = Plan{};
    way_.clear();
}

bool RoadPlanner::in_reset_zone(Vec3 p) const {
    return std::any_of(zones_.begin(), zones_.end(), [&](const TrackZone& z) {
        return (z.z_limit == 0.0f || p.z < z.z_limit) && z.contains(p.x, p.y);
    });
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

RoadPlanner::Way RoadPlanner::hold(const Plan& plan) const {
    return {plan, {plan.reverse != 0 ? 0.0f : plan.offset * 0.5f, tail_, 0, kProbeSteps}};
}

std::vector<RoadPlanner::Other> RoadPlanner::others() const {
    std::vector<Other> all;
    for (const RoadObstacle& o : sim_.obstacles())
        all.push_back({o.distance, o.lateral, o.height, o.speed, o.lateral_speed, o.half_length, o.half_width});
    constexpr float kHalfLength = 2.2f, kHalfWidth = 0.8f;  // m
    for (size_t k = 1; k < sim_.racer_count(); ++k) {
        const Vehicle& car = *sim_.racer(k).vehicle;
        const RouteSample& at = sim_.race().racer(k).sample;
        const Vec3 v = car.velocity();
        const float along = v.x * at.tangent.x + v.y * at.tangent.y;
        all.push_back({at.distance, at.lateral, car.position().z, along, 0.0f, kHalfLength, kHalfWidth});
    }
    return all;
}

void RoadPlanner::judge_place(Run& run, const std::vector<Other>& others) const {
    const Vec3 p = run.car.position();
    const double driven = run.steps * static_cast<double>(kStep);  // s
    const bool zones_on = driven >= sim_.race().reset_hold(0);
    if ((zones_on && in_reset_zone(p)) || (run.car.velocity().z < -25.0f && run.car.wheels_on_ground() == 0)) {
        run.penalty += kLost;
        run.lost = true;
        return;
    }
    const Vec3 d = line_.points[size_t(run.at)].pos - p;
    run.penalty += 0.15f * (std::max)(0.0f, sim::hypot(d.x, d.y) - kLineRoom);
    // Verkehr und die anderen Rennautos, mit gleichem Tempo auf der Route weitergedacht.
    const Route& route = sim_.race().route();
    const auto later = static_cast<float>(driven);
    const RouteSample me = run.cursor.update(route, p);
    for (const Other& o : others) {
        if (std::fabs(o.height - p.z) > 4.0f) continue;
        const float along = route.wrap_distance(o.distance + o.speed * later, me.distance);
        if (std::fabs(along) > o.half_length + 3.0f) continue;
        const float beside = o.lateral + o.lateral_speed * later - me.lateral;
        if (std::fabs(beside) < o.half_width + 1.2f) run.penalty += 12.0f;
    }
}

void RoadPlanner::advance(Run& run, const Plan& plan, int steps, const std::vector<Other>& others) const {
    std::vector<SphereContact> scratch;
    int contacts = 0;
    const int n = int(line_.points.size());
    for (int i = 0; i < steps && !run.lost; ++i) {
        run.car.step(controls(run.car, run.at, plan), kStep);
        // Wände kosten nichts extra: das Tempo, das sie nehmen, steckt schon in der Probefahrt. Mit Strafe fuhr er an
        // Engstellen vorsichtig und war auf den Zeitfahrten bis 15 s langsamer.
        resolve_track_contacts(sim_.collision(), run.car, scratch, contacts);
        const int next = nearest_line_point(line_, run.car.position(), run.at, closed_);
        int ahead = next - run.at;
        if (closed_ && ahead < -n / 2) ahead += n;
        if (closed_ && ahead > n / 2) ahead -= n;
        run.at = next;
        run.travelled += float(ahead) * kStation;
        ++run.steps;
        if (i % kPlaceSteps == kPlaceSteps - 1) judge_place(run, others);
    }
}

float RoadPlanner::probe(const Way& way, const std::vector<Other>& others) const {
    const Vehicle& car = *sim_.racer(0).vehicle;
    Run run{car, RouteCursor(sim_.race().racer(0).sample, car.position()), index_};
    run.car.set_pre_race(false);
    int left = kProbeSteps;
    for (const Plan& plan : way) {
        const int steps = (std::min)(left, plan.steps);
        advance(run, plan, steps, others);
        left -= steps;
    }
    // Anteil im laufenden Linienstück, damit nahe Ergebnisse unterscheidbar sind.
    const int n = int(line_.points.size());
    const int after = closed_ ? (run.at + 1) % n : (std::min)(run.at + 1, n - 1);
    const int before = after == run.at ? run.at - 1 : run.at;
    const Vec3 along = normalize(line_.points[size_t(after)].pos - line_.points[size_t(before)].pos);
    const float fine = dot(along, run.car.position() - line_.points[size_t(run.at)].pos);
    return run.travelled + fine + run.car.forward_speed() - run.penalty;  // 1 m/s am Ende zählt wie 1 m
}

std::vector<float> RoadPlanner::probe_all(const std::vector<Way>& ways, const std::vector<Other>& others) const {
    std::vector<float> scores(ways.size());
    parallel_probes(ways.size(), [&](size_t i) { scores[i] = probe(ways[i], others); });
    return scores;
}

std::vector<float> RoadPlanner::probe_plans(const std::vector<Plan>& plans, const std::vector<Other>& others) const {
    std::vector<Way> ways;
    ways.reserve(plans.size());
    for (const Plan& plan : plans) ways.push_back(hold(plan));
    return probe_all(ways, others);
}

std::vector<RoadPlanner::Plan> RoadPlanner::choices(bool stuck) const {
    std::vector<Plan> plans = {plan_.reverse != 0 ? Plan{} : plan_};
    for (const float offset : {0.0f, -2.5f, 2.5f, -5.0f, 5.0f})
        for (const float pace : {1.0f, 1.25f, 1.55f, 0.75f}) plans.push_back({offset, pace, 0});
    // Zeitfahrt (allein auf der Strecke): jede Sekunde zählt, feinere Auswahl. Rennen brauchen sie nicht.
    if (sim_.racer_count() == 1)
        for (const float offset : {-1.25f, 1.25f, -3.75f, 3.75f, -7.0f, 7.0f, 0.0f})
            for (const float pace : {0.9f, 1.1f, 1.4f, 2.0f}) plans.push_back({offset, pace, 0});
    plans.push_back({0, 0.45f, 0});
    if (stuck)
        for (const int steer : {-1, 1, 2}) plans.push_back({0, 1, steer});
    return plans;
}

// A reset can put the car right in front of a reset zone and facing it (1004 in reverse at (1615, 229)). Every way
// forward ends in the zone then, only backing off leads out.
void RoadPlanner::try_backing_off(std::vector<Plan>& plans, std::vector<float>& scores,
                                  const std::vector<Other>& others) const {
    const bool lost = *std::max_element(scores.begin(), scores.end()) < -0.5f * kLost;
    if (!lost) return;
    std::vector<Plan> away;
    for (const int steps : {Plan{}.steps, kBackOffSteps})
        for (const int steer : {-1, 1, 2}) away.push_back({0, 1, steer, steps});
    const std::vector<float> more = probe_plans(away, others);
    plans.insert(plans.end(), away.begin(), away.end());
    scores.insert(scores.end(), more.begin(), more.end());
}

float RoadPlanner::random() {
    return float((xorshift_next(random_) >> 7) % 20001) / 10000.0f - 1.0f;
}

RoadPlanner::Way RoadPlanner::rest_of_way() const {
    Way way = way_;
    way.front().steps -= kReplanSteps;
    if (way.front().steps > 0) return way;
    way.erase(way.begin());
    way.insert(way.end() - 1, Plan{0, tail_, 0, kPieceSteps});
    return way;
}

// One to three pieces in a row get another place beside the line, another pace or both.
RoadPlanner::Way RoadPlanner::changed(Way way) {
    enum class Change { Offset, Pace, Both };
    const float size = xorshift_next(random_) & 0x100u ? 1.0f : 0.35f;
    const auto first = size_t((xorshift_next(random_) >> 7) % kPieces);
    const size_t last = (std::min)(kPieces, first + 1 + (xorshift_next(random_) >> 7) % 3);
    const auto change = Change((xorshift_next(random_) >> 7) % 3);
    const float offset = change == Change::Pace ? 0.0f : random() * 5.0f * size;
    const float pace = change == Change::Offset ? 0.0f : random() * 0.45f * size;
    for (size_t i = first; i < last; ++i) {
        way[i].offset = std::clamp(way[i].offset + offset, -kMostOffset, kMostOffset);
        way[i].pace = std::clamp(way[i].pace + pace, kLeastPace, kMostPace);
    }
    return way;
}

RoadPlanner::Way RoadPlanner::improve(const Plan& best, const std::vector<Other>& others) {
    const Plan on_line{0, tail_, 0, kPieceSteps};
    Way line(kPieces, on_line);
    line.push_back({0, tail_, 0, kProbeSteps});
    Way held = line;
    for (int i = 0; i < Plan{}.steps / kPieceSteps; ++i) held[size_t(i)] = {best.offset, best.pace, 0, kPieceSteps};

    std::vector<Way> tries;
    if (!way_.empty()) tries.push_back(rest_of_way());
    tries.push_back(std::move(held));
    tries.push_back(std::move(line));
    Way top = tries.front();
    float top_score = -1e30f;
    for (int round = 0; round < kRounds; ++round) {
        while (tries.size() < kTries) tries.push_back(changed(top));
        const std::vector<float> scores = probe_all(tries, others);
        const auto best_try = size_t(std::max_element(scores.begin(), scores.end()) - scores.begin());
        if (scores[best_try] > top_score) top_score = scores[best_try], top = tries[best_try];
        tries.clear();
    }
    return top;
}

VehicleControls RoadPlanner::drive(float dt) {
    const Vehicle& car = *sim_.racer(0).vehicle;
    index_ = nearest_line_point(line_, car.position(), index_, closed_);
    slow_for_ = car.speed() < 3.0f ? slow_for_ + dt : 0.0f;
    hold_ -= dt;
    if (hold_ <= 0) {
        hold_ = kReplan - 0.001f;
        const bool stuck = slow_for_ > 0.5f || car.forward_speed() < -1.0f;
        std::vector<Plan> plans = choices(stuck);
        const std::vector<Other> around = others();
        std::vector<float> scores = probe_plans(plans, around);
        if (!stuck && car.forward_speed() < kReverseBelow) try_backing_off(plans, scores, around);
        // Die bisherige Wahl steht vorn und hat einen kleinen Vorsprung: sonst pendelt der Fahrer zwischen gleich
        // guten.
        Plan best = plans.front();
        float best_score = scores.front() + 0.5f;
        for (size_t i = 1; i < plans.size(); ++i)
            if (scores[i] > best_score) best_score = scores[i], best = plans[i];
        plan_ = best;
        // Ein begonnenes Zurücksetzen nicht nach 0,2 s wieder abbrechen.
        if (plan_.reverse != 0) hold_ = 0.8f;
        if (plan_.reverse != 0 || best_score < -0.5f * kLost) {
            way_.clear();
        } else {
            way_ = improve(plan_, around);
            plan_ = {way_.front().offset, way_.front().pace};
        }
    }
    return controls(car, index_, plan_);
}

}  // namespace nfsu::autopilot
