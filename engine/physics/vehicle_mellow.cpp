// The simple vehicle physics of Speed.exe 1.4, called MellowMover there (constructor 0x4740d0, frame 0x474a90): what
// opponents and traffic that was hit drive with (game/mover_choice.h). Body, aerodynamics and steering aid are the ones
// of the full physics (vehicle.cpp). Engine, gearbox, springs and tyres are one simple part (0x475070): no clutch,
// gears change at once, the engine turns with the wheels, the tyre force grows with the slip up to a limit.
// docs/module-dynamics.md, "The second physics class: MellowMover".
#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "physics/body_force.h"
#include "physics/dynamics_tables.h"
#include "physics/rigid_body.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

using rigid::kGravity;  // 9.8, on the wheel loads (0x474aeb)
using rigid::length;

constexpr float kStep = 0.0084f;             // 0x6fff10: n = int(dt / 0.0084) + 1
constexpr float kImpactGravity = 12.25f;     // 0x6ffde8, the same after an impact (car+0x38 == 1)
constexpr float kHandbrakeShare = 0.5f;      // 0x6cc7dc: the handbrake brakes all wheels at half strength
constexpr float kRadPerSecToRpm = 9.5493f;   // 0x6ccb78
constexpr float kRpmToRadPerSec = 0.10472f;  // 0x6ccab4
constexpr float kWheelTurns = 628.318f;      // 0x6ccbc8: a hundred turns, the angle for drawing starts again there

// Wheel speeds 0x475530
constexpr float kWheelInertia = 0.008f;  // 0x6b71b8
constexpr float kIdleThrottle = 0.05f;   // 0x6cc964
constexpr float kBrakeTorque = 2.5f;     // 0x6b7198
constexpr float kBrakePerSpin = -0.2f;   // 0x6ccc14
constexpr float kMaxBrakeSpin = 20.0f;   // 0x6ccb4c, rad/s
constexpr float kDriveBoostGain = 3.0f;  // 0x6b71c0: rubber band above 1 on the drive torque
constexpr float kForceBoostGain = 2.5f;  // 0x6b71c4: the same on the tyre force
constexpr float kReactionPts[3][2] = {{0.0f, 0.05f}, {2.0f, 0.322f}, {20.0f, 0.5f}};  // 0x705e60
constexpr dyn::PairTable kReaction{3, kReactionPts};  // 0x705e78: lever of the tyre force over the speed

// Locks and gears 0x4757d0
constexpr float kLockBrake = 0.95f;     // 0x6cc968
constexpr float kLockSpin = 30.0f;      // 0x6b719c
constexpr float kUnlockBrake = 0.2f;    // 0x6cc960
constexpr float kFrontDriveMax = 0.2f;  // 0x6cc960: below this rear share the front wheels turn the engine
constexpr float kRearDriveMin = 0.8f;   // 0x6cc95c: above it the rear wheels, else both

// Springs 0x475a00
constexpr float kNoGroundCos = 0.001f;   // 0x6cc8bc
constexpr float kNoGround = -100.0f;     // 0x6ccd64
constexpr float kRateMinStep = 0.0001f;  // 0x6ccab0

// Tyres 0x475d00
constexpr float kTyreStiffness = 1.25f;  // 0x6b71a0 along the wheel, 0x6b71a4 across it: per m/s slip and load
constexpr float kRollingSlip = 0.05f;    // 0x6b71b0: above this slip the friction of the car counts
constexpr float kSlidingSlip = 6.0f;     // 0x6b71cc
constexpr float kForceLimit = 4.0f;      // 0x6b71b4, times load
constexpr float kHoldBrake = 0.4f;       // 0x6cca20
constexpr float kHoldSpeed = 0.1f;       // 0x6cc7b8
constexpr float kMaxSavedForce = 50.0f;  // 0x6b71d8
// Friction of a car after its rating RideInfo+0x428, 0x474203
constexpr float kFrictionMin = 0.25f;  // 0x6b71a8
constexpr float kFrictionMax = 0.5f;   // 0x6b71ac
constexpr float kRatingMin = 140.0f;   // 0x6f0d58
constexpr float kRatingMax = 771.0f;   // 0x6f0d5c

// Spin damping with fewer than two wheels down, 0x474dd0
constexpr float kLooseSpinPts[3][2] = {{0.0f, 0.0f}, {0.1f, 0.0f}, {2.0f, 20.0f}};  // 0x705e80
constexpr dyn::PairTable kLooseSpin{3, kLooseSpinPts};                              // 0x705e98

// The tyres compute with angles of 16 bits, cut off (Atan2ToAngle16 0x564db0, 0x475fcb).
constexpr float kAngleSteps = 10430.378f;  // 0x6cca4c, per rad
float cut_angle(float rad) {
    return std::trunc(rad * kAngleSteps) / kAngleSteps;
}

float friction_of(float rating) {
    const float share = std::clamp((rating - kRatingMin) / (kRatingMax - kRatingMin), 0.0f, 1.0f);
    return kFrictionMin + (kFrictionMax - kFrictionMin) * share;
}

}  // namespace

struct Vehicle::Mellow {
    Vehicle& car;
    const CarInfo& info = car.info_;
    // Rubber band car+0x404 on engine and tyres (0x474d40), above 1 more than proportional.
    const float power = car.power_scale_;
    const float over = std::max(power - 1.0f, 0.0f);
    // 0x474b45: one brake for all wheels.
    const float brake = std::max(car.brake_, kHandbrakeShare* car.handbrake_);
    const float steer = car.steer_word_angle();  // both front wheels alike

    void frame_setup() const;
    void substep(float h) const;
    void update_parts() const;
    void add_forces() const;
    void settle() const;

private:
    void set_preload() const;
    [[nodiscard]] float engine_torque() const;
    [[nodiscard]] float wheel_accel(size_t i, float torque) const;
    void spring_travel(Wheel& w) const;
    void spring_force(Wheel& w) const;
    void axles(Wheel& w) const;
    void lock_wheels() const;
    void gearbox() const;
    [[nodiscard]] float gear_rpm(int gear) const;
    void tyre(Wheel& w, float heading, float friction) const;
    [[nodiscard]] Vec3 hold_on_slope(const Wheel& w, bool below_limit) const;
};

// 0x474a90 before the substeps. body+0x1e0 stays 0: no limit on the yaw torque.
void Vehicle::Mellow::frame_setup() const {
    car.body_switches();
    car.body_.yaw_cap = 0;
    set_preload();
}

// 0x475460: weight and downforce, shared by the position of the axles.
void Vehicle::Mellow::set_preload() const {
    const float front = info.wheels[0].position.x, rear = info.wheels[2].position.x;
    const float rear_half = (front - info.cg_offset.x) / (front - rear) * 0.5f;
    const float gravity = car.reset_state_ == 1 ? kImpactGravity : kGravity;
    const float aero = car.aero_active_ ? (info.aero[0] + info.aero[1]) * std::max(car.forward_speed_, 0.0f) : 0.0f;
    const float weight = aero * info.aero[2] + gravity * car.body_.mass;
    for (Wheel& w : car.w_) w.preload = weight * (w.axle == 0 ? 0.5f - rear_half : rear_half);
}

// PhysicsSystem::IntegrateStep 0x46aa40 with this part: rates, Euler, the parts again, new forces.
void Vehicle::Mellow::substep(float h) const {
    car.h_ = h;
    Body& b = car.body_;
    Vec3 dpos, daxis[3], dp, dl;
    float drest = 0;
    car.derivative_body(dpos, daxis, dp, dl, drest);
    const float torque = engine_torque();
    car.engine_torque_ = torque;
    float accel[4];
    for (size_t i = 0; i < 4; ++i) accel[i] = wheel_accel(i, torque);

    b.pos = b.pos + dpos * h;
    for (int k = 0; k < 3; ++k) b.axis[k] = b.axis[k] + daxis[k] * h;
    b.momentum = b.momentum + dp * h;
    b.ang_momentum = b.ang_momentum + dl * h;
    b.rest += drest * h;
    for (size_t i = 0; i < 4; ++i) car.w_[i].omega += accel[i] * h;

    settle();
    rigid::make_square(b.axis);
}

// 0x474ca0: everything that follows from a new state, the bump stops and the forces for the next substep.
void Vehicle::Mellow::settle() const {
    update_parts();
    if (car.bottom_out_impulses()) update_parts();
    add_forces();
}

// Torque curve and engine brake at the speed of the engine, which the rubber band stretches.
float Vehicle::Mellow::engine_torque() const {
    const EngineInfo& e = info.engine;
    const float throttle = car.throttle_;
    if (throttle < kIdleThrottle && car.engine_.omega <= e.idle_rpm * kRpmToRadPerSec) return 0;
    const float rpm = car.rpm() / power;
    const dyn::UniformTable pull{9, e.idle_rpm, e.max_rpm, car.torque_curve_.data()};
    const dyn::UniformTable drag{3, e.idle_rpm, e.max_rpm, e.engine_brake.data()};
    float torque = pull(rpm) * throttle - drag(rpm) * (1.0f - throttle);
    if (car.nitro_.start != 0) {
        const dyn::UniformTable nitro{9, e.idle_rpm, e.redline_rpm, dyn::kNitroTorqueData};
        torque += nitro(rpm) * info.nitrous_strength;
    }
    return torque;
}

// 0x475530 for wheel i. The final drive of the other axle is used here, as in the original (0x47563d).
float Vehicle::Mellow::wheel_accel(size_t i, float torque) const {
    const Wheel& w = car.w_[i];
    if (w.locked) return 0;
    const TransmissionInfo& t = info.transmission;
    const bool front = w.axle == 0;
    const float share = front ? 1.0f - t.rear_drive_split : t.rear_drive_split;
    const float final_drive = front ? t.final_drive_rear : t.final_drive_front;
    const float drive = torque * final_drive * t.ratios[size_t(car.drivetrain_.gear)] * share * 0.5f;
    const float spin = std::clamp(w.omega, -kMaxBrakeSpin, kMaxBrakeSpin);
    const float braking = kBrakeTorque * brake * spin * kBrakePerSpin;
    const float drive_gain = kDriveBoostGain * over + 1.0f;
    const float force_gain = (kForceBoostGain * over + 1.0f) * kTyreStiffness;
    float lever = kReaction(length(car.body_.vel));
    if (share > 0) lever = lever / (drive_gain * force_gain) * share;
    return (drive_gain * drive + braking - lever * w.fx) / kWheelInertia;
}

// 0x4757d0.
void Vehicle::Mellow::update_parts() const {
    car.aux_body();
    for (Wheel& w : car.w_) spring_travel(w);
    lock_wheels();
    gearbox();
}

// 0x475bf0 and the first half of 0x475a00. The partner wheel of the anti-roll bar already counts with its new travel if
// it comes first, so the force follows right here.
void Vehicle::Mellow::spring_travel(Wheel& w) const {
    const SuspensionInfo& s = car.susp_of(w);
    Vec3 arm;
    car.to_world(w.attach, arm);
    const Vec3 p = car.body_.pos + arm;
    float drop = kNoGround;
    GroundHit hit;
    if (car.ground_.query(p, hit) && !hit.is_wall) {
        w.normal = hit.normal;
        w.surface = hit.surface;
        const float c = dot(car.body_.axis[2], hit.normal);
        if (!(c < kNoGroundCos)) drop = (hit.height - p.z) / c;
    }
    const float old = w.x;
    const float raw = drop + w.radius;
    w.spring_contact = raw >= s.min_travel;
    w.x = std::clamp(raw, s.min_travel, s.max_travel);
    w.x_rate = (w.x - old) / std::max(car.h_, kRateMinStep);
    spring_force(w);
    axles(w);
}

void Vehicle::Mellow::spring_force(Wheel& w) const {
    w.spring_force = 0;
    if (!w.spring_contact) return;
    const SuspensionInfo& s = car.susp_of(w);
    const float force = (std::max(w.x, 0.0f) * s.progressive + 1.0f) * s.spring * w.x +
                        (w.x_rate > 0 ? s.bump : s.rebound) * w.x_rate + w.preload +
                        (w.x - car.w_[size_t(w.partner)].x) * s.anti_roll;
    w.spring_force = std::max(force, 0.0f);
}

// Wheel axles and hub for drawing and effects.
void Vehicle::Mellow::axles(Wheel& w) const {
    const float angle = w.axle == 0 ? steer : 0.0f;
    const float c = sim::cos(angle), s = sim::sin(angle);
    w.local_axis[0] = {c, s, 0};
    w.local_axis[1] = {-s, c, 0};
    w.local_axis[2] = {0, 0, 1};
    for (int k = 0; k < 3; ++k) car.to_world(w.local_axis[k], w.world_axis[k]);
    Vec3 r;
    car.to_world(w.attach + Vec3{0, 0, w.x}, r);
    w.hub = car.body_.pos + r;
    w.contact = w.hub - w.normal * w.radius;
}

void Vehicle::Mellow::lock_wheels() const {
    for (Wheel& w : car.w_) {
        if (brake > kLockBrake && std::fabs(w.omega) < kLockSpin) {
            w.locked = 1;
            w.omega = 0;
        }
        if (brake < kUnlockBrake) w.locked = 0;
    }
}

// Engine speed in gear, straight from the driven wheels.
float Vehicle::Mellow::gear_rpm(int gear) const {
    const TransmissionInfo& t = info.transmission;
    const float front = (car.w_[1].omega + car.w_[0].omega) * t.final_drive_front * 0.5f * kRadPerSecToRpm;
    const float rear = (car.w_[3].omega + car.w_[2].omega) * t.final_drive_rear * 0.5f * kRadPerSecToRpm;
    float shaft = (front + rear) * 0.5f;
    if (t.rear_drive_split < kFrontDriveMax)
        shaft = front;
    else if (t.rear_drive_split > kRearDriveMin)
        shaft = rear;
    return shaft * t.ratios[size_t(gear)];
}

// Second half of 0x4757d0: gears change at once, several in one step if need be.
void Vehicle::Mellow::gearbox() const {
    DriveTrain& d = car.drivetrain_;
    int gear = d.gear;
    float rpm = gear_rpm(gear);
    if (car.gear_request_ == -1) {
        gear = std::max(gear, 2);  // out of neutral the engine speed only follows in the next step
        while (gear - 1 < info.transmission.gear_count && rpm > d.up_rpm[size_t(gear)]) rpm = gear_rpm(++gear);
        while (gear > 2 && rpm < d.down_rpm[size_t(gear)]) rpm = gear_rpm(--gear);
    } else if (car.gear_request_ == 0) {
        gear = 0;
        rpm = gear_rpm(gear);
    }
    d.gear = d.target = gear;
    car.engine_.omega = std::clamp(rpm, info.engine.idle_rpm, info.engine.max_rpm) * kRpmToRadPerSec;
}

// PostStep 0x474d10.
void Vehicle::Mellow::add_forces() const {
    const float heading = cut_angle(car.heading());
    const float friction = friction_of(car.measure_.value);
    Body& b = car.body_;
    for (Wheel& w : car.w_) {
        w.in_contact = w.spring_contact;
        w.load = w.spring_force;
        tyre(w, heading, friction);
        Vec3 arm;
        car.to_world(w.attach, arm);
        add_force_at(b.force, b.torque, w.world_force, arm);
    }
    car.aero_forces();
    if (car.reset_state_ != 1 && car.wheels_on_ground_ < 2)  // 0x474dd0
        b.torque = b.torque - b.omega * (kLooseSpin(length(b.omega)) * b.mass);
}

// 0x475d00 for one wheel: force against the slip of the wheel, in proportion to slip and load. fx and fy are kept in
// the system of the car, not of the wheel, because the next substep brakes the wheel with fx (0x47577b).
void Vehicle::Mellow::tyre(Wheel& w, float heading, float friction) const {
    w.sliding = false;
    w.fx = w.fy = 0;
    w.world_force = {};
    w.grip_use = 0;
    if (!w.in_contact) return;
    const Body& b = car.body_;
    Vec3 arm;
    car.to_world(w.attach, arm);
    const float vx = b.vel.x - b.omega.z * arm.y, vy = b.vel.y + b.omega.z * arm.x;
    const float angle = heading + (w.axle == 0 ? steer : 0.0f);
    const float c = sim::cos(angle), s = sim::sin(angle);
    const float across = c * vy - s * vx, along = c * vx + s * vy;
    const float slip_long = along - w.radius * w.omega;
    w.slip = w.slip_hold = -slip_long;
    w.slip_angle = sim::atan2(across, std::fabs(along));
    const float slip = sim::hypot(slip_long, across);
    const float grip = slip > kRollingSlip * power ? friction * power : 1.0f;
    w.sliding = slip > kSlidingSlip;

    const float stiffness = -kTyreStiffness * grip * w.load;
    const Vec3 force = w.local_axis[0] * (stiffness * slip_long) + w.local_axis[1] * (stiffness * across);
    car.to_world({force.x, force.y, w.load}, w.world_force);
    const float size = sim::hypot(w.world_force.x, w.world_force.y);
    const float limit = kForceLimit * w.load * power;
    const float scale = (size > limit ? limit / size : 1.0f) * (kForceBoostGain * over + 1.0f);
    w.grip_use = limit > 0 ? std::min(size / limit, 1.0f) : 0.0f;
    w.world_force.x *= scale;
    w.world_force.y *= scale;
    w.world_force = w.world_force - hold_on_slope(w, size < limit);

    const float saved = sim::hypot(force.x, force.y);
    const float keep = saved > kMaxSavedForce ? kMaxSavedForce / saved : 1.0f;
    w.fx = force.x * keep;
    w.fy = force.y * keep;
}

// The load stands along the axis of the car, on a slope it would push the car downhill (0x4760d2).
Vec3 Vehicle::Mellow::hold_on_slope(const Wheel& w, bool below_limit) const {
    const Vec3 left = car.body_.axis[1], up = car.body_.axis[2];
    const float push = w.load / up.z;
    if (w.locked || (brake > kHoldBrake && length(car.body_.vel) < kHoldSpeed)) return {up.x * push, up.y * push, 0};
    if (!below_limit) return {};
    return {std::fabs(left.x) * up.x * push, std::fabs(left.y) * up.y * push, 0};
}

void Vehicle::mellow_frame(float dt) {
    const Mellow mellow{*this};
    mellow.frame_setup();
    const int n = static_cast<int>(dt / kStep) + 1;
    const float h = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) mellow.substep(h);
    for (Wheel& w : w_) w.angle = std::fmod(w.angle + w.omega * dt, kWheelTurns);
}

void Vehicle::refit_parts() {
    if (mover_ == Mover::Mellow)
        Mellow{*this}.settle();
    else
        settle();
}

// 0x426110 deletes the old mover and builds the new one from CarState (0x474640, 0x4782c0).
void Vehicle::set_mover(Mover m) {
    if (m == mover_) return;
    mover_ = m;
    body_.rest = 0;
    for (Wheel& w : w_) {
        w.x = w.x_rate = w.fx = w.fy = w.torque = w.avg_torque = w.slip = 0;
        w.locked = 0;
        w.direction = 1;
        w.sliding = false;
        w.grip_scale = w.slide_scale = 1;
    }
    DriveTrain& d = drivetrain_;
    d.target = d.gear;
    d.state = 3;
    d.clutch = 1;
    d.pending = 0;
    d.last_slip_rpm = 0;
    h_ = 0;
    if (m == Mover::Mellow) {
        const Mellow mellow{*this};
        mellow.frame_setup();
        mellow.update_parts();
        mellow.update_parts();  // twice in the original too (0x474719, 0x474ca0): the springs start without a jerk
        mellow.add_forces();
    } else {
        handbrake_ramp_ = 1;
        frame_setup(0);
        aux_all();
        post_step();
    }
    refresh_state();
}

}  // namespace nfsu
