#include "autopilot/drag_planner.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <vector>

#include "autopilot/parallel.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStep = RaceSimulation::kStep;
constexpr int kDecide = 9;           // frames between two decisions
constexpr int kPress = 2;            // frames a lane key stays pressed
constexpr int kSecond = 18;          // step of the second lane key in the probe run
constexpr float kHeatLift = 0.6f;    // hot engine, off the throttle
constexpr float kShiftSpin = 4.0f;   // m/s slip of the driven wheels, no shifting up above it
constexpr float kLaneGain = 1.5f;    // m a lane key or the brake has to gain, else the car weaves and loses speed
constexpr float kPedalGain = 0.02f;  // m other pedals have to gain

}  // namespace

// Every retry looks ahead for another time, so it drives another race.
DragPlanner::DragPlanner(const RaceSimulation& sim, int attempt) : sim_(sim) {
    static constexpr int kLook[] = {180, 240, 150, 210, 270, 120, 300, 165};
    probe_steps_ = kLook[size_t(attempt) % std::size(kLook)];
}

VehicleControls DragPlanner::controls(const Vehicle& car, const Pedals& pedals, bool brake) const {
    VehicleControls c;
    const bool hot = car.engine_heat() >= kHeatLift;
    const int gear = car.gear();
    const int gears = car.info().transmission.gear_count;
    const bool limit = gear >= gears && car.rpm() >= car.info().engine.redline_rpm - 60.0f;
    c.throttle = !brake && !(hot && car.speed() > 10.0f) && !limit ? pedals.throttle : 0.0f;
    c.brake = brake ? 1.0f : 0.0f;
    // Spinning wheels drive the revs up: do not shift then, else the car climbs into the highest gear almost at a
    // standstill and crawls.
    float spin = 0;
    for (int i = 0; i < 4; ++i)
        if (car.wheel(i).drive_share > 0) spin = (std::max)(spin, car.wheel(i).slip_speed);
    if (gear >= 1 && !car.shifting()) {
        if (gear < gears && car.rpm() >= car.shift_up_rpm(gear) - pedals.shift_early && spin < kShiftSpin)
            c.shift = 1;
        else if (gear >= 2 && car.rpm() < car.downshift_floor_rpm(gear))
            c.shift = -1;
    }
    c.nitrous = pedals.nitrous && !brake && !hot && car.nitrous_left() > 0 && !car.nitrous_on() && gear >= 2 &&
                car.wheels_on_ground() == 4;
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
    for (int i = 0; i < probe_steps_; ++i) {
        VehicleControls in = controls(car, plan.pedals, i < plan.brake);
        const int key = i < kPress ? plan.first : (i >= kSecond && i < kSecond + kPress) ? plan.second : 0;
        in.steer = float(-key);  // steering right (negative) picks the lane with the larger lateral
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
        // Traffic and opponents go on at the same speed. Traffic ahead mostly means a total loss.
        for (const RoadObstacle& o : sim_.obstacles())
            if (meet(o.distance + o.speed * t, o.lateral + o.lateral_speed * t, o.height, o.half_length, o.half_width))
                return travelled - 500.0f + t * 100.0f;  // the later, the easier to avoid
        for (size_t k = 1; k < sim_.racer_count(); ++k) {
            const Vehicle& other = *sim_.racer(k).vehicle;
            const RouteSample s = route.project(other.position() + other.velocity() * t);
            if (meet(s.distance, s.lateral, other.position().z, 2.2f, 0.8f)) penalty += 4.0f;
        }
    }
    return travelled + car.forward_speed() - penalty;
}

DragPlanner::Plan DragPlanner::best_of(const std::vector<Plan>& plans, float margin) const {
    std::vector<float> scores(plans.size());
    parallel_probes(plans.size(), [&](size_t i) { scores[i] = probe(plans[i]); });
    size_t best = 0;
    for (size_t i = 1; i < plans.size(); ++i)
        if (scores[i] > scores[best] + (best == 0 ? margin : 0.0f)) best = i;
    return plans[best];
}

DragPlanner::Plan DragPlanner::choose_plan() const {
    std::vector<Plan> plans;
    for (const int brake : {0, 30, 90})
        for (const int first : {0, -1, 1})
            for (const int second : {0, -1, 1}) plans.push_back({first, second, brake, plan_.pedals});
    const Plan lane = best_of(plans, kLaneGain);

    plans = {lane};
    for (const float throttle : {1.0f, 0.8f, 0.6f})
        for (const float shift_early : {300.0f, 150.0f, 75.0f, 25.0f, -50.0f})
            for (const bool nitrous : {true, false})
                plans.push_back({lane.first, lane.second, lane.brake, {throttle, shift_early, nitrous}});
    return best_of(plans, kPedalGain);
}

ActionState DragPlanner::drive() {
    if (frame_ % kDecide == 0) {
        plan_ = choose_plan();
        frame_ = 0;
    }
    const VehicleControls c = controls(*sim_.racer(0).vehicle, plan_.pedals, plan_.brake > 0);
    ActionState s;
    s.value[static_cast<size_t>(GameAction::Throttle)] = c.throttle;
    s.value[static_cast<size_t>(GameAction::Brake)] = c.brake;
    s.steer_axis = frame_ < kPress ? float(-plan_.first) : 0.0f;
    s.has_steer_axis = true;
    ++frame_;
    // Shifting and nitrous are keys: press once, then let go.
    shift_held_ = c.shift != 0 && !shift_held_;
    s.value[static_cast<size_t>(c.shift < 0 ? GameAction::ShiftDown : GameAction::ShiftUp)] = shift_held_ ? 1.0f : 0.0f;
    nitro_held_ = c.nitrous && !nitro_held_;
    s.value[static_cast<size_t>(GameAction::Nitrous)] = nitro_held_ ? 1.0f : 0.0f;
    return s;
}

}  // namespace nfsu::autopilot
