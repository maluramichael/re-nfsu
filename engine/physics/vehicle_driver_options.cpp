// What the two rows of the options menu change in the physics (docs/module-dynamics.md, "Stability control and shift
// assist"): stability control (car+0x400) and, in drag, the shift assist (RealDriver+0x284). Read in Speed.exe 1.4.
// With both on, the car drives as it does without these options.
#include <algorithm>
#include <cmath>

#include "physics/dynamics_tables.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kRadPerSecToRpm = 9.5493f;  // 0x6ccb78

// Handbrake 0x477960
constexpr float kBoostAbove = 0.2f;    // 0x6cc960
constexpr float kBoost = 0.5f;         // 0x6cc7dc
constexpr float kBoostMinSlip = 0.3f;  // 0x6b7108
constexpr float kBoostMaxMph = 80.0f;  // 0x6b710c
// Yaw torque 0x477c1c
constexpr float kCounterYawCap = 20.0f;     // 0x6b7110
constexpr float kCounterYawMinSlip = 0.1f;  // 0x6cc7b8
constexpr float kSlipMinSpeed = 1.0f;       // 0x6b72dc
// Rear grip after a contact, 0x42a0c0 with the points at 0x706450
constexpr double kContactHelpSeconds = 4.0;  // 0x6b7bf4
constexpr float kContactHelpPts[4][2] = {{0.0f, 0.0f}, {0.4f, 1.0f}, {1.0f, 1.0f}, {2.0f, 0.0f}};
constexpr dyn::PairTable kContactHelp{4, kContactHelpPts};
// Grip of the rear wheels 0x5872b0
constexpr float kSlowRearGrip = 0.85f;         // 0x6f0798
constexpr float kRearGripFrom = 13.4108f;      // 0x6cca60: 30 mph
constexpr float kRearGripPerSpeed = 0.11185f;  // 0x6cca5c: all of it at 50 mph
// Clutch pedal 0x46dac0
constexpr float kClutchClosed = 0.95f;        // 0x6cc968
constexpr float kClutchOpen = 0.05f;          // 0x6cc964
constexpr float kMissedShiftSeconds = 0.45f;  // 0x6b71f8

}  // namespace

// 0x477960: a pulled handbrake bites harder; without stability control only once the car slides.
float Vehicle::handbrake_with_boost(float handbrake, float slip, float mph) const {
    if (!(handbrake > kBoostAbove)) return handbrake;
    const bool sliding = std::fabs(slip) > kBoostMinSlip && mph < kBoostMaxMph;
    if (!stability_control_ && !sliding) return handbrake;
    return handbrake + kBoost;
}

// Arguments of 0x4773f0: without stability control the rear only gets its extra grip for two seconds after a contact.
float Vehicle::rear_grip_gain() const {
    if (stability_control_) return info_.rear_assist_base + info_.rear_assist_gain;
    const double age = double(time_) - last_collision_time_;
    const float help = age < kContactHelpSeconds ? kContactHelp(static_cast<float>(age)) : 0.0f;
    return info_.rear_assist_gain * help + info_.rear_assist_base;
}

// 0x477c1c: phys+0x288 with stability control. Without it phys+0x28c; where that is 0, only a car that already turns
// out of its slide is held. 0 = no limit.
float Vehicle::yaw_torque_cap() const {
    if (stability_control_) return info_.yaw_limit;
    if (info_.yaw_limit_alt != 0) return info_.yaw_limit_alt;
    const float slip = forward_speed_ >= kSlipMinSpeed ? slip_angle() : 0.0f;
    return slip * body_.ang_momentum.z < 0 && std::fabs(slip) > kCounterYawMinSlip ? kCounterYawCap : 0.0f;
}

// 0x5872b0: without stability control the rear wheels hold 15 % less up to 30 mph, and all from 50 mph.
float Vehicle::free_rear_grip(const Wheel& w) const {
    if (w.locked || w.omega < 0 || w.axle == 0) return 1.0f;
    const float share = std::clamp((forward_speed_ - kRearGripFrom) * kRearGripPerSpeed, 0.0f, 1.0f);
    return share * (1.0f - kSlowRearGrip) + kSlowRearGrip;
}

// RealDriver::Update 0x4616e6 and DriveTrain 0x46dac0: without the shift assist the clutch follows the pedal. Into and
// out of neutral and reverse the original still changes gear by itself (type 4 instead of 3).
void Vehicle::driver_clutch(const VehicleControls& c) {
    DriveTrain& d = drivetrain_;
    if (c.shift_assist || c.automatic || mode_ != DriveMode::Drag) {
        d.foot_clutch = false;
        return;
    }
    if (gear_request_ != d.gear && (gear_request_ <= 1 || d.gear <= 1))
        d.foot_clutch = false;
    else if (d.pending == 0)
        d.foot_clutch = true;
    if (!d.foot_clutch) return;
    const float closed = 1.0f - std::clamp(c.clutch, 0.0f, 1.0f);
    if (closed > kClutchClosed) {
        d.clutch = 1;
        d.state = 3;
    } else if (closed < kClutchOpen) {
        d.clutch = 0;
        d.state = 1;
    } else {
        d.state = closed > d.clutch ? 2 : 0;
        d.clutch = closed;
    }
}

// DriveTrain 0x46e894: the gear only goes in with the clutch pressed, otherwise the shift is missed.
void Vehicle::foot_gearbox(int request) {
    DriveTrain& d = drivetrain_;
    if (request == d.gear) return;
    if (d.state != 1) {
        d.pending = 0;
        d.missed_shift = time_;
        gear_request_ = d.gear;  // the driver gets the old gear back (0x4776ac)
        return;
    }
    d.pending = 1;
    d.target = request;
    rate_shift(d.engaged_rpm);
}

// DriveTrain::Update 0x46db7f: nothing opens or closes the clutch but the pedal, and the throttle always counts in
// full.
void Vehicle::aux_foot_drivetrain() {
    DriveTrain& d = drivetrain_;
    d.idle_brake = d.row[24];
    engine_.throttle_scale = 1;
    if (d.state == 3) {
        d.engaged_rpm = engine_.omega * kRadPerSecToRpm;
        if (d.launch > 0 && boost_start_ == 0) boost_start_ = time_;
        if (d.gear != 1) sync_engine_and_wheels();
    } else if (d.state == 1 && d.pending != 0) {
        d.pending = 0;
        d.gear = d.target;
    }
    if (d.missed_shift > 0) {  // 0x46dec3: no throttle after a missed shift
        engine_.throttle_scale = 0;
        if (time_ - d.missed_shift >= kMissedShiftSeconds) d.missed_shift = 0;
        return;
    }
    shift_boost();
}

}  // namespace nfsu
