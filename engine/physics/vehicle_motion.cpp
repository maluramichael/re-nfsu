#include "physics/vehicle_motion.h"

#include <cmath>

#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kRadPerSecToRpm = 9.5493f;  // 0x6ccb78
constexpr float kShortestAxis = 0.5f;       // shorter than this before the correction: broken data

}  // namespace

bool square_axes(Vec3& forward, Vec3& left) {
    const float length = std::sqrt(dot(forward, forward));
    if (!(length > kShortestAxis)) return false;
    forward = forward * (1 / length);
    left = left - forward * dot(left, forward);
    const float side = std::sqrt(dot(left, left));
    if (!(side > kShortestAxis)) return false;
    left = left * (1 / side);
    return true;
}

VehicleMotion Vehicle::motion() const {
    VehicleMotion m;
    m.position = body_.pos;
    m.forward = body_.axis[0];
    m.left = body_.axis[1];
    m.velocity = body_.vel;
    m.spin = body_.ang_momentum;
    for (size_t i = 0; i < 4; ++i) m.wheel_speed[i] = w_[i].omega;
    m.rpm = rpm();
    m.gear = gear();
    m.nitrous = nitrous_on();
    return m;
}

void Vehicle::set_motion(const VehicleMotion& m) {
    body_.momentum = m.velocity * body_.mass;
    body_.ang_momentum = m.spin;
    for (size_t i = 0; i < 4; ++i) {
        w_[i].omega = m.wheel_speed[i];
        w_[i].direction = 1;
    }
    engine_.omega = m.rpm / kRadPerSecToRpm;
    const int internal_gear = m.gear + 1;
    if (drivetrain_.target != internal_gear) {
        drivetrain_.gear = drivetrain_.target = internal_gear;
        drivetrain_.state = internal_gear == 1 ? 1 : 3;
        drivetrain_.clutch = internal_gear == 1 ? 0.0f : 1.0f;
    }
    if (gear_request_ > 0) gear_request_ = internal_gear;
    if (m.nitrous) {
        nitrous_update(true);
    } else {
        stop_nitrous();
    }
    set_pose(m.position, m.forward, m.left);
}

void Vehicle::set_pose(Vec3 center_of_mass, Vec3 forward, Vec3 left) {
    body_.pos = center_of_mass;
    body_.axis[0] = forward;
    body_.axis[1] = left;
    body_.axis[2] = cross(forward, left);
    h_ = 0;  // the jump is no movement of the springs
    aux_all();
    refresh_state();
}

}  // namespace nfsu
