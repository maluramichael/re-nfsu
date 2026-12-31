#include "autopilot/drift_driver.h"

#include <algorithm>

#include "core/sim_math.h"

namespace nfsu::autopilot {
namespace {

float wrap_angle(float a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

}  // namespace

VehicleControls follow_drift_line(const AiDriver& line, const Vehicle& car, float distance, float max_speed) {
    const Vec3 p = car.position();
    const float speed = car.speed();
    Vec3 target;
    float heading = 0;
    line.line_pose(distance + 9.0f + speed * 0.45f, target, heading);
    // Steer by where the car goes, not by where it points: in a drift it points beside the way on purpose.
    const Vec3 v = car.velocity();
    const float course = speed > 3.0f ? sim::atan2(v.y, v.x) : car.heading();
    const float to = sim::atan2(target.y - p.y, target.x - p.x);
    VehicleControls c;
    c.steer = std::clamp(wrap_angle(to - course) * 2.0f + wrap_angle(course - car.heading()) * 0.8f, -1.0f, 1.0f);
    c.throttle = speed < max_speed ? 1.0f : 0.0f;
    return c;
}

DriftFrame probe_frame(const RaceSimulation& sim, const Vehicle& car) {
    const RacerStatus& me = sim.race().racer(0);
    DriftFrame f;
    f.dt = RaceSimulation::kStep;
    f.now = sim.drift_clock();
    f.progress = me.progress;
    f.lap = (std::max)(me.max_lap, 0);
    f.top_speed = car.theoretical_top_speed();
    return f;
}

void advance_probe_frame(DriftFrame& f, const Vehicle& car, float impact, float laps) {
    f.progress += laps;
    f.now += f.dt;
    f.speed = car.speed();
    f.forward_speed = car.forward_speed();
    f.slip = f.forward_speed < 1.0f ? 0.0f : car.slip_angle();
    f.yaw_rate = car.yaw_rate();
    f.impact = impact;
    f.wall = impact > 0;
    f.x = car.position().x;
    f.y = car.position().y;
    f.bonus_wheels = 0;
    for (int k = 0; k < 4; ++k) f.bonus_wheels += car.wheel(k).grounded && car.wheel(k).surface == 3;
}

}  // namespace nfsu::autopilot
