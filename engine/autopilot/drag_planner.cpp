#include "autopilot/drag_planner.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "autopilot/parallel.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStep = RaceSimulation::kStep;
constexpr int kDecide = 9;             // Bilder zwischen zwei Entscheidungen
constexpr int kPress = 2;              // Bilder, die eine Spurtaste gedrückt bleibt
constexpr int kSecond = 18;            // Schritt der zweiten Spurtaste in der Probefahrt
constexpr int kProbeSteps = 180;       // 3 s Vorausschau
constexpr float kHeatLift = 0.6f;      // heißer Motor, vom Gas
constexpr float kShiftEarly = 150.0f;  // U/min vor der Schaltdrehzahl (das Über-Auto dreht schnell hoch)
constexpr float kShiftSpin = 4.0f;     // m/s Schlupf der Antriebsräder, darüber kein Hochschalten (traction)

}  // namespace

DragPlanner::DragPlanner(const RaceSimulation& sim, int attempt) : sim_(sim) {
    static const Style kStyles[] = {{1.0f, false}, {0.6f, false}, {1.0f, true},  {0.6f, true},
                                    {0.8f, false}, {0.75f, true}, {0.5f, false}, {0.9f, true}};
    style_ = kStyles[size_t(attempt) % (sizeof(kStyles) / sizeof(kStyles[0]))];
}

VehicleControls DragPlanner::pedals(const Vehicle& car, bool brake) const {
    VehicleControls c;
    const bool hot = car.engine_heat() >= kHeatLift;
    const int gear = car.gear();
    const int gears = car.info().transmission.gear_count;
    const bool limit = gear >= gears && car.rpm() >= car.info().engine.redline_rpm - 60.0f;
    c.throttle = !brake && !(hot && car.speed() > 10.0f) && !limit ? style_.gas : 0.0f;
    c.brake = brake ? 1.0f : 0.0f;
    // Durchdrehende Räder treiben die Drehzahl hoch: mit traction dann nicht schalten, sonst klettert der Wagen fast
    // im Stand in den höchsten Gang und kriecht.
    float spin = 0;
    for (int i = 0; style_.traction && i < 4; ++i)
        if (car.wheel(i).drive_share > 0) spin = (std::max)(spin, car.wheel(i).slip_speed);
    if (gear >= 1 && !car.shifting()) {
        if (gear < gears && car.rpm() >= car.shift_up_rpm(gear) - kShiftEarly && spin < kShiftSpin)
            c.shift = 1;
        else if (style_.traction && gear >= 2 && car.rpm() < car.downshift_floor_rpm(gear))
            c.shift = -1;
    }
    c.nitrous =
        !brake && !hot && car.nitrous_left() > 0 && !car.nitrous_on() && gear >= 2 && car.wheels_on_ground() == 4;
    return c;
}

float DragPlanner::probe(const Plan& plan) const {
    Vehicle car = *sim_.racer(0).vehicle;
    DragRace drag = sim_.drag()->with_player(car);
    const Route& route = sim_.race().route();
    std::optional<Train> train = sim_.train() ? std::optional(*sim_.train()) : std::nullopt;
    std::vector<SphereContact> scratch;
    int contacts = 0;
    float penalty = 0, travelled = 0;
    float at = route.project(car.position()).distance;
    car.set_pre_race(false);
    for (int i = 0; i < kProbeSteps; ++i) {
        VehicleControls in = pedals(car, i < plan.brake);
        const int key = i < kPress ? plan.first : (i >= kSecond && i < kSecond + kPress) ? plan.second : 0;
        in.steer = float(-key);  // Lenktaste rechts (negativ) wählt die Spur mit größerer Querablage
        car.step(drag.controls(0, in, true, false, kStep), kStep);
        const float wall = resolve_track_contacts(sim_.collision(), car, scratch, contacts);
        drag.impact(0, std::max(wall, car.road_impulse()), CrashInto::Wall);
        if (train) {
            train->watch(car);
            train->step(double(kStep));
            drag.impact(0, train->collide(car), CrashInto::Train);
        }
        drag.after_step(0, true);
        if (drag.car(0).status != 0) return travelled - 2000.0f;
        if (i % 3 != 2) continue;
        const Vec3 p = car.position();
        const RouteSample me = route.project(p);
        travelled += route.wrap_distance(me.distance, at);
        at = me.distance;
        if (sim_.fell_out(car)) return travelled - 1000.0f;
        const float t = float(i) * kStep;
        auto meet = [&](float distance, float lateral, float height, float half_length, float half_width) {
            if (std::fabs(height - p.z) > 4.0f) return false;
            if (std::fabs(route.wrap_distance(distance, me.distance)) > half_length + 2.4f) return false;
            return std::fabs(lateral - me.lateral) < half_width + 1.1f;
        };
        // Verkehr und Gegner mit gleichem Tempo weitergedacht. Verkehr voraus heißt meist Totalschaden.
        for (const RoadObstacle& o : sim_.obstacles())
            if (meet(o.distance + o.speed * t, o.lateral + o.lateral_speed * t, o.height, o.half_length, o.half_width))
                return travelled - 500.0f + t * 100.0f;  // je später, desto eher lässt es sich noch vermeiden
        for (size_t k = 1; k < sim_.racer_count(); ++k) {
            const Vehicle& other = *sim_.racer(k).vehicle;
            const RouteSample s = route.project(other.position() + other.velocity() * t);
            if (meet(s.distance, s.lateral, other.position().z, 2.2f, 0.8f)) penalty += 4.0f;
        }
    }
    return travelled + car.forward_speed() - penalty;
}

ActionState DragPlanner::drive() {
    if (frame_ % kDecide == 0) {
        std::vector<Plan> plans;
        for (const int brake : {0, 30, 90})
            for (const int first : {0, -1, 1})
                for (const int second : {0, -1, 1}) plans.push_back({first, second, brake});
        std::vector<float> scores(plans.size());
        parallel_probes(plans.size(), [&](size_t i) { scores[i] = probe(plans[i]); });
        Plan best = plans.front();
        float best_score = scores.front() + 0.5f;  // ohne Not weder Taste noch Bremse
        for (size_t i = 1; i < plans.size(); ++i)
            if (scores[i] > best_score) best_score = scores[i], best = plans[i];
        plan_ = best;
        frame_ = 0;
    }
    const VehicleControls c = pedals(*sim_.racer(0).vehicle, plan_.brake > 0);
    ActionState s;
    s.value[static_cast<size_t>(GameAction::Throttle)] = c.throttle;
    s.value[static_cast<size_t>(GameAction::Brake)] = c.brake;
    s.steer_axis = frame_ < kPress ? float(-plan_.first) : 0.0f;
    s.has_steer_axis = true;
    ++frame_;
    // Schalten und Nitro sind Tasten: einmal drücken, dann loslassen.
    shift_held_ = c.shift != 0 && !shift_held_;
    s.value[static_cast<size_t>(c.shift < 0 ? GameAction::ShiftDown : GameAction::ShiftUp)] = shift_held_ ? 1.0f : 0.0f;
    nitro_held_ = c.nitrous && !nitro_held_;
    s.value[static_cast<size_t>(GameAction::Nitrous)] = nitro_held_ ? 1.0f : 0.0f;
    return s;
}

}  // namespace nfsu::autopilot
