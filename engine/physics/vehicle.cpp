#include "physics/vehicle.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nfsu {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadPerSecToRpm = 9.549304f;  // 0x6ccb78 (60/2pi), 0x46cff0

// --- Werte aus Speed.exe (Abbild 1.4, Adresse = Fundort, gelesen mit Caliko06-Notizen als Wegweiser) ---
constexpr float kGravity = 9.8f;              // 0x7000ac, wird mit der Masse +0x110 multipliziert
constexpr float kBaseGrip = 0.85f;            // 0x6ffdd8: this+0x78 * 0.85 auf allen vier Rädern (0x4774a0, Rundkurs/Sprint)
constexpr float kAssistCap = 0.35f;           // 0x6ffdd4 (physics.md a)
constexpr float kAssistSpeed = 30.0f;         // v/30 in 0x4773f0 (physics.md a)
constexpr float kAssistMinSpeed = 1.0f;       // 0x6b72dc: Schräglauf zählt erst ab 1 m/s Vorwärtsfahrt
constexpr float kAssistHandbrakeSlip = 20.0f * kDegToRad;  // physics.md a: keine Hilfe bei Handbremse > 0.5 und |slip| < 20 Grad
constexpr float kRampUp = 1.0f;               // 0x6b70fc: this+0x7c steigt 1/s
constexpr float kRampDown = 20.0f;            // 0x6b7100: fällt 20/s bei Handbremse >= 0.5
constexpr float kRampMin = 0.5f;              // 0x6b7104
constexpr float kHandbrakeBoostAbove = 0.2f;  // 0x6cc960: Handbremseingang > 0.2 bekommt +0.5 (0x4774a0)
constexpr float kBrakeFactor = 4.0f;          // 0x6f0784
constexpr float kHandbrakeFactor = 10.0f;     // 0x6f0788
constexpr float kLockFactor = 1.2f;           // 0x6f078c (Wheel::LockTest 0x587220)
constexpr float kSlideSpeed = 0.5f;           // 0x6f0780: Gleitzweig ab |r*omega - v| > 0.5 m/s
constexpr float kDriveBoost = 1.5f;           // 0x6f0878: Antriebskraft zählt im Reibkreis 1.5-fach (0x587830)
constexpr float kLateralGain = 2.5f;          // 0x6f086c
constexpr float kLateralLoad = 0.8f;          // 0x6f0870
constexpr float kTorqueBoost = 1.05f;         // 0x700024 (Engine+0x74 gesetzt; accel.md rechnet es dem Spieler zu)
constexpr float kLimiterMargin = 50.0f;       // 0x6b7214: Begrenzer greift ab max_rpm - 50
constexpr float kLimiterCut = 0.05f;          // 0x700004: Unterbrechung 0.05 s (Index 0 der Tabelle, vermutet Spieler)
constexpr float kShiftScanStep = 50.0f;       // 0x6b7244 (0x46d1c0)
constexpr float kShiftFallback = 100.0f;      // 0x6cc9f8: ohne Treffer redline - 100
constexpr float kClutchOpen = 3.0f;           // 0x700034[0] = -3: Kupplung öffnet mit 3 * Rate
constexpr float kClutchClose = 1.5f;          // 0x70003c = 1.5: schließt mit 1.5 * Rate
constexpr float kIdleThrottle = 0.3f;         // DriveTrain::Idling 0x46e540: Gas < 0.3 und Drehzahl <= Leerlauf

// Seitenkraft-Tabellen (Zeiger 0x6f084c..0x6f0864, Daten 0x6f07bc..): Index = Schräglauf / Spitze * 6,
// je 6 Stützstellen über x = 0.8 * Last / tire[+4] von 0 bis 10 (UniformTable 0x583ea0, geklemmt).
constexpr float kLateralTables[7][6] = {
    {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
    {0.0f, 1.2f, 2.3f, 3.0f, 3.0f, 2.8f},
    {0.0f, 1.7f, 3.2f, 4.3f, 5.1f, 5.2f},
    {0.0f, 1.8f, 3.5f, 4.9f, 5.8f, 6.1f},
    {0.0f, 1.83f, 3.6f, 5.0f, 5.96f, 6.4f},
    {0.0f, 1.86f, 3.7f, 5.1f, 6.13f, 6.7f},
    {0.0f, 1.9f, 3.8f, 5.2f, 6.3f, 7.1f},
};

// Größter Radeinschlag in Grad über der Vorwärtsgeschwindigkeit 0..160 (car+0x3d0 = CarState+0x390, m/s):
// UniformTable 0x705f48, Daten 0x700178 (tuning.md "steering", Lenkbegrenzer 0x460a80).
constexpr float kSteerLimit[10] = {45.0f, 23.0f, 11.0f, 5.5f, 4.0f, 3.1f, 2.9f, 2.9f, 2.9f, 2.9f};

// --- Eigene Annahmen (vermutet), wo die Notizen nichts belegen ---
constexpr float kCgHeight = 0.45f;        // Schwerpunkthöhe für die Lastverlagerung (Original: Federung 0x588580)
constexpr float kAccelFilter = 0.05f;     // Zeitkonstante der Lastverlagerung in s
constexpr float kWheelInertia = 0.0012f;  // Rad in t*m²
constexpr float kSlipRelax = 20.0f;       // Abbau des Radschlupfs im Haftzweig, 1/s
constexpr float kSlipFloorSpeed = 2.0f;   // untere Grenze von |v_längs| im Schräglaufwinkel (Stabilität bei Schritttempo)
constexpr float kSlideFloor = 0.3f;       // untere Grenze des Gleitvektors (weich statt Vorzeichensprung)
constexpr float kBrakeRampSpeed = 0.5f;   // Bremskraft läuft unter 0.5 m/s linear aus
constexpr float kRolling = 0.015f;        // Rollwiderstand je kN Last
constexpr float kSteerRate = 4.0f;        // Lenkgeschwindigkeit, Vollausschlag je s (Original 0x460de0 nicht nachgebaut)
constexpr float kSteerReturn = 6.0f;      // Rückstellung zur Mitte
constexpr float kDownShift = 0.75f;       // Rückschalten unter 75 % der Drehzahl nach dem Hochschalten
constexpr float kFreeRevRate = 8.0f;      // Annäherung der freien Motordrehzahl, 1/s
constexpr float kProbeUp = 0.6f;          // Bodenabfrage so weit über dem Aufstandspunkt (größte Stufe)
constexpr float kGroundSnap = 0.05f;      // bis zu diesem Abstand gilt das Auto als aufliegend

float clamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float sign(float v) { return v < 0 ? -1.0f : 1.0f; }

// UniformTable::Lookup 0x583ea0: n Stützstellen gleichmäßig von x0 bis x1, linear, an beiden Enden geklemmt.
float uniform_lookup(const float* data, int n, float x0, float x1, float x) {
    if (!(x > x0)) return data[0];
    if (x >= x1) return data[n - 1];
    const float t = (x - x0) / (x1 - x0) * static_cast<float>(n - 1);
    const int i = static_cast<int>(t);
    if (i >= n - 1) return data[n - 1];
    return data[i] + (data[i + 1] - data[i]) * (t - static_cast<float>(i));
}

// Wheel::LateralForceCurve 0x587740 (Zweig [0x6f0868] = 1, im Abbild gesetzt).
float lateral_force(float slip_abs, float load, const TireInfo& tire) {
    const float x = kLateralLoad * load / tire.load_scale;
    const float index = slip_abs / kDegToRad / tire.peak_slip_deg * 6.0f;
    float v;
    if (index >= 6.0f) {
        v = uniform_lookup(kLateralTables[6], 6, 0.0f, 10.0f, x);
    } else {
        const int i = static_cast<int>(index);
        const float a = uniform_lookup(kLateralTables[i], 6, 0.0f, 10.0f, x);
        const float b = uniform_lookup(kLateralTables[i + 1], 6, 0.0f, 10.0f, x);
        v = a + (b - a) * (index - static_cast<float>(i));
    }
    return v * tire.lateral_scale * kLateralGain;
}

float wrap_angle(float a) {
    while (a > kPi) a -= 2 * kPi;
    while (a <= -kPi) a += 2 * kPi;
    return a;
}

}  // namespace

Vehicle::Vehicle(const CarInfo& info, const GroundSource& ground) : info_(info), ground_(ground) {
    torque_curve_ = info_.effective_torque();
    const TransmissionInfo& t = info_.transmission;
    // accel.md §1.3: fd = split * [0x1bc] + (1 - split) * [0x1b8].
    final_drive_ = t.rear_drive_split * t.final_drive_rear + (1 - t.rear_drive_split) * t.final_drive_front;

    float fx = 0, rx = 0, ly = 0, ry = 0, wheel_z = 0, radius = 0;
    int nf = 0, nr = 0, nl = 0, nrt = 0;
    for (size_t i = 0; i < 4; ++i) {
        const CarWheelInfo& wi = info_.wheels[i];
        WheelState& w = wheels_[i];
        w.front = wi.position.x > 0;
        w.left = wi.position.y > 0;
        if (w.front) fx += wi.position.x, ++nf;
        else rx += wi.position.x, ++nr;
        if (w.left) ly += wi.position.y, ++nl;
        else ry += wi.position.y, ++nrt;
        wheel_z += wi.position.z;
        radius += wi.radius;
        // Antrieb: Achsanteil aus phys+0x1c0, je Rad die Hälfte (0x46e020 teilt je Achspaar 0.5).
        w.drive_share = 0.5f * (w.front ? 1 - t.rear_drive_split : t.rear_drive_split);
    }
    if (nf != 2 || nr != 2 || nl != 2 || nrt != 2)
        throw std::runtime_error("Auto " + info_.name + ": Radpositionen ergeben nicht 2 vorn, 2 hinten, 2 links, 2 rechts");
    front_x_ = fx / 2;
    rear_x_ = rx / 2;
    track_ = ly / 2 - ry / 2;
    front_axle_share_ = -rear_x_ / (front_x_ - rear_x_);
    ride_height_ = radius / 4 - wheel_z / 4;
    if (!(info_.mass > 0) || !(info_.inertia.z > 0) || !(front_x_ > rear_x_) || !(track_ > 0))
        throw std::runtime_error("Auto " + info_.name + ": Masse, Trägheit oder Radstand unplausibel");
    compute_shift_points();
    reset({0, 0, 0}, 0);
}

void Vehicle::compute_shift_points() {
    // DriveTrain::DriveTrain -> 0x46d1c0 (accel.md §1.6): ab (idle+redline)/2 in 50er-Schritten bis zur
    // Drehzahl, bei der das Radmoment im nächsten Gang größer ist; sonst redline - 100. Letzter Gang: redline.
    const EngineInfo& e = info_.engine;
    const int n = info_.transmission.gear_count;
    shift_up_.fill(e.redline_rpm);
    auto curve = [&](float rpm) { return uniform_lookup(torque_curve_.data(), 9, e.idle_rpm, e.max_rpm, rpm); };
    for (int g = 1; g < n; ++g) {
        const float q = gear_ratio(g + 1) / gear_ratio(g);
        float found = e.redline_rpm - kShiftFallback;
        for (float rpm = (e.idle_rpm + e.redline_rpm) * 0.5f; rpm < e.redline_rpm; rpm += kShiftScanStep) {
            if (curve(rpm) < curve(rpm * q) * q) {
                found = rpm;
                break;
            }
        }
        shift_up_[static_cast<size_t>(g)] = found;
    }
}

float Vehicle::shift_up_rpm(int gear) const {
    if (gear < 1 || gear > info_.transmission.gear_count) return info_.engine.redline_rpm;
    return shift_up_[static_cast<size_t>(gear)];
}

float Vehicle::down_shift_rpm(int gear) const {
    // vermutet: Drehzahl direkt nach dem Hochschalten in diesen Gang, davon 75 %.
    if (gear <= 1) return 0;
    return shift_up_rpm(gear - 1) * gear_ratio(gear) / gear_ratio(gear - 1) * kDownShift;
}

float Vehicle::gear_ratio(int gear) const {
    // Index 0 = Rückwärts, 1 = Leerlauf, 2.. = Gänge (0x46d9f0: info+0x20+gear*4).
    const int i = gear + 1;
    if (i < 0 || i >= static_cast<int>(info_.transmission.ratios.size())) return 0;
    return info_.transmission.ratios[static_cast<size_t>(i)];
}

void Vehicle::reset(Vec3 position, float heading) {
    position_ = position;
    heading_ = heading;
    velocity_ = {};
    yaw_rate_ = 0;
    vertical_speed_ = 0;
    steer_angle_ = steer_input_ = 0;
    handbrake_ramp_ = 1;
    accel_long_ = accel_lat_ = 0;
    gear_ = shift_target_ = 1;
    clutch_ = 1;
    rpm_ = info_.engine.idle_rpm;
    limiter_time_ = 0;
    for (WheelState& w : wheels_) {
        w.slip_speed = w.slip_angle = w.grip_use = w.force_x = w.force_y = w.spin_angle = 0;
        w.sliding = w.locked = false;
    }
    // Auf den Boden setzen: so tun, als käme das Auto von genau hier.
    GroundHit hit;
    if (ground_.query({position.x, position.y, position.z + kProbeUp}, hit) && !hit.is_wall)
        position_.z = hit.height + ride_height_;
    grounded_ = true;
    follow_ground(position_, kSubstep);
    vertical_speed_ = 0;
}

void Vehicle::resolve_contact(Vec3 normal, float depth) {
    Vec3 n = {normal.x, normal.y, 0};
    const float len = std::sqrt(dot(n, n));
    if (len < 0.1f || depth <= 0) return;
    n = n * (1 / len);
    position_.x += n.x * depth;
    position_.y += n.y * depth;
    const float into = velocity_.x * n.x + velocity_.y * n.y;
    if (into < 0) {
        // Vermutet: kaum Abprallen (0.2), Reibung an der Wand nimmt 10 % der Gleitgeschwindigkeit je Kontakt.
        constexpr float kBounce = 0.2f, kScrape = 0.9f;
        Vec3 along = {velocity_.x - n.x * into, velocity_.y - n.y * into, 0};
        velocity_.x = along.x * kScrape - n.x * into * kBounce;
        velocity_.y = along.y * kScrape - n.y * into * kBounce;
        yaw_rate_ *= 0.7f;
    }
    for (WheelState& w : wheels_) {
        w.contact.x += n.x * depth;
        w.contact.y += n.y * depth;
    }
}

float Vehicle::speed() const { return std::sqrt(velocity_.x * velocity_.x + velocity_.y * velocity_.y); }

float Vehicle::forward_speed() const { return velocity_.x * std::cos(heading_) + velocity_.y * std::sin(heading_); }

float Vehicle::slip_angle() const {
    // CarState::GetSlipAngle 0x464ed0: Richtung minus atan2(v). Hier Fahrt minus Blick, damit positiv = Heck links.
    if (speed() < 0.1f) return 0;
    return wrap_angle(std::atan2(velocity_.y, velocity_.x) - heading_);
}

void Vehicle::step(const VehicleControls& controls, float dt) {
    if (!(dt > 0)) return;
    const int n = std::max(1, static_cast<int>(std::ceil(dt / kSubstep - 1e-4f)));
    const float h = dt / static_cast<float>(n);
    VehicleControls c = controls;
    for (int i = 0; i < n; ++i) {
        substep(c, h);
        c.shift = 0;  // Schaltwunsch nur einmal
    }
}

void Vehicle::update_steering(const VehicleControls& c, float dt) {
    const float target = clamp(c.steer, -1, 1);
    const float rate = (std::fabs(target) < std::fabs(steer_input_) || target * steer_input_ < 0) ? kSteerReturn : kSteerRate;
    const float d = target - steer_input_;
    steer_input_ += clamp(d, -rate * dt, rate * dt);
    const float limit = uniform_lookup(kSteerLimit, 10, 0.0f, 160.0f, std::fabs(forward_speed()));
    steer_angle_ = steer_input_ * limit * kDegToRad;
}

void Vehicle::request_gear(int gear) {
    const int n = info_.transmission.gear_count;
    gear = std::max(-1, std::min(n, gear));
    if (gear != gear_) shift_target_ = gear;
}

void Vehicle::update_gearbox(const VehicleControls& c, float throttle, float brake, float coupled_rpm, float dt) {
    const float rate = info_.transmission.clutch_rate;
    if (shift_target_ != gear_) {
        // DriveTrain::GetDerivative 0x46dfa0: Kupplung auf, Gang wechseln, Kupplung zu.
        clutch_ -= kClutchOpen * rate * dt;
        if (clutch_ <= 0) {
            clutch_ = 0;
            gear_ = shift_target_;
        }
        return;
    }
    if (clutch_ < 1) {
        clutch_ = std::min(1.0f, clutch_ + kClutchClose * rate * dt);
        return;
    }
    const int n = info_.transmission.gear_count;
    const float fs = forward_speed();
    if (!c.automatic) {
        if (c.shift != 0) request_gear(gear_ + c.shift);
        return;
    }
    // Automatik (vermutet, der Originalablauf ist nicht nachgezeichnet; Schaltpunkte selbst aus 0x46d1c0).
    if (gear_ == 0) {
        request_gear(1);
    } else if (gear_ == -1) {
        if (c.throttle > 0.1f && c.brake < 0.05f && fs > -0.5f) request_gear(1);
    } else if (brake > 0.1f && throttle < 0.05f && std::fabs(fs) < 0.5f && speed() < 0.5f) {
        request_gear(-1);
    } else if (gear_ < n && rpm_ >= shift_up_rpm(gear_) && throttle > 0 && grounded_) {
        request_gear(gear_ + 1);
    } else if (gear_ > 1 && coupled_rpm < down_shift_rpm(gear_)) {
        request_gear(gear_ - 1);
    }
}

float Vehicle::engine_torque(float throttle) const {
    // Engine::ComputeTorque 0x46cff0: Kurve(rpm) * Skala * Gas [* 1.05], Motorbremse -(1 - Gas) * Kurve3(rpm).
    const EngineInfo& e = info_.engine;
    const float thr = limiter_time_ > 0 ? 0.0f : throttle;
    const float drive = uniform_lookup(torque_curve_.data(), 9, e.idle_rpm, e.max_rpm, rpm_) * kTorqueBoost * thr;
    const float braking = uniform_lookup(e.engine_brake.data(), 3, e.idle_rpm, e.max_rpm, rpm_);
    return drive - (1 - thr) * braking;
}

void Vehicle::substep(const VehicleControls& c, float dt) {
    const EngineInfo& e = info_.engine;
    float throttle = clamp(c.throttle, 0, 1);
    float brake = clamp(c.brake, 0, 1);
    if (c.automatic && gear_ == -1) std::swap(throttle, brake);  // vermutet: im Rückwärtsgang gibt "Bremse" Gas
    const float handbrake = clamp(c.handbrake, 0, 1);

    update_steering(c, dt);
    // this+0x7c (physics.md a): fällt 20/s ab Handbremse 0.5, steigt 1/s, Bereich 0.5..1.
    handbrake_ramp_ = handbrake < 0.5f ? std::min(1.0f, handbrake_ramp_ + kRampUp * dt)
                                       : std::max(kRampMin, handbrake_ramp_ - kRampDown * dt);

    // --- Motor und Antrieb ---
    float wheel_omega = 0;  // mittlere Winkelgeschwindigkeit der angetriebenen Räder, gewichtet
    const float cos_h = std::cos(heading_), sin_h = std::sin(heading_);
    const float vx = velocity_.x * cos_h + velocity_.y * sin_h;
    const float vy = -velocity_.x * sin_h + velocity_.y * cos_h;
    for (size_t i = 0; i < 4; ++i) {
        const WheelState& w = wheels_[i];
        const CarWheelInfo& wi = info_.wheels[i];
        const float cvx = vx - yaw_rate_ * wi.position.y;
        const float cvy = vy + yaw_rate_ * wi.position.x;
        const float sa = w.front ? steer_angle_ : 0.0f;
        const float v_long = cvx * std::cos(sa) + cvy * std::sin(sa);
        wheel_omega += w.drive_share * (v_long + w.slip_speed) / wi.radius;
    }
    const float total_ratio = gear_ratio(gear_) * final_drive_;
    const float coupled_rpm = std::fabs(wheel_omega * total_ratio) * kRadPerSecToRpm;

    update_gearbox(c, throttle, brake, coupled_rpm, dt);

    const float ratio_now = gear_ratio(gear_) * final_drive_;
    // DriveTrain::Idling 0x46e540: wenig Gas und Antrieb nicht über Leerlauf -> Kupplung trennt.
    const bool idling = gear_ == 0 || (throttle < kIdleThrottle && coupled_rpm <= e.idle_rpm);
    const float engaged = idling ? 0.0f : clutch_;
    // Freie Drehzahl (vermutet): Leerlauf bis max nach Gas. Anfahrdrehzahl idle + [phys+0x1b0]*(redline-idle) (0x46d1c0 Eintrag 1, vermutet).
    const float free_target = e.idle_rpm + throttle * (e.max_rpm - e.idle_rpm);
    const float launch = e.idle_rpm + info_.transmission.launch_fraction * (e.redline_rpm - e.idle_rpm) * throttle;
    const float free_rpm = rpm_ + (free_target - rpm_) * std::min(1.0f, kFreeRevRate * dt);
    const float wheel_rpm = std::fabs(wheel_omega * ratio_now) * kRadPerSecToRpm;
    // Anfahrdrehzahl nur beim Anfahren (1. Gang, Rückwärts); in höheren Gängen hängt der Motor an den Rädern.
    const bool starting_off = gear_ == 1 || gear_ == -1;
    const float floor_rpm = starting_off ? std::max(launch, e.idle_rpm) : e.idle_rpm;
    const float tied_rpm = std::max(wheel_rpm, floor_rpm);
    rpm_ = engaged * tied_rpm + (1 - engaged) * free_rpm;
    rpm_ = clamp(rpm_, e.idle_rpm, e.max_rpm);  // 0x46ca90 klemmt die Motordrehzahl auf idle..max
    limiter_time_ = std::max(0.0f, limiter_time_ - dt);
    if (rpm_ > e.max_rpm - kLimiterMargin) limiter_time_ = kLimiterCut;  // 0x46ca90
    engine_output_ = engine_torque(throttle);
    // Schleifende Kupplung (Motor über der Raddrehzahl) überträgt nur Moment in Fahrtrichtung, keine Motorbremse
    // (vermutet; die Kupplungsmomente von DriveTrain::ApplyClutchTorque 0x46e020 sind nicht nachgebaut).
    const bool clutch_slipping = wheel_rpm < floor_rpm;
    const float transmitted = clutch_slipping ? std::max(0.0f, engine_output_) : engine_output_;
    const float axle_torque = transmitted * ratio_now * engaged;

    // --- Lasten ---
    const float m = info_.mass;
    const float weight = m * kGravity * (grounded_ ? std::max(0.0f, ground_normal_.z) : 0.0f);
    const float wheelbase = front_x_ - rear_x_;
    const float d_long = m * accel_long_ * kCgHeight / wheelbase * 0.5f;

    // Hinterachshilfe 0x4773f0 (physics.md a), Rundkurs/Sprint: 1 + |body+0x38| + min(0.35, (p280+p284)*(v/30)*|slip|).
    const float car_slip = forward_speed() >= kAssistMinSpeed ? std::fabs(slip_angle()) : 0.0f;
    const float pitch_term = std::fabs(forward_.z);  // body+0x38, vermutet z der Vorwärtsachse

    float fx_sum = 0, fy_sum = 0, torque = 0;
    for (size_t i = 0; i < 4; ++i) {
        WheelState& w = wheels_[i];
        const CarWheelInfo& wi = info_.wheels[i];
        const TireInfo& tire = w.front ? info_.front_tire : info_.rear_tire;
        const float axle_share = w.front ? front_axle_share_ : 1 - front_axle_share_;
        float load = weight * axle_share * 0.5f + (w.front ? -d_long : d_long);
        load += (w.left ? -1.0f : 1.0f) * m * accel_lat_ * kCgHeight / track_ * axle_share;
        w.load = (grounded_ && w.grounded) ? std::max(0.0f, load) : 0.0f;
        w.steer = w.front ? steer_angle_ : 0.0f;
        w.force_x = w.force_y = 0;
        const float r = wi.radius;
        if (w.load <= 0) {
            w.sliding = w.locked = false;
            w.grip_use = 0;
            w.slip_speed *= std::max(0.0f, 1 - kSlipRelax * dt);
            continue;
        }

        const float cvx = vx - yaw_rate_ * wi.position.y;
        const float cvy = vy + yaw_rate_ * wi.position.x;
        const float cs = std::cos(w.steer), sn = std::sin(w.steer);
        const float v_long = cvx * cs + cvy * sn;
        const float v_lat = -cvx * sn + cvy * cs;

        // Griffskala wheel+0x178 (0x4774a0): 0.85 überall; hinten zusätzlich ((Hilfe - 1) * Rampe + 1).
        // Abweichung: Im Original wirkt der Faktor kumulativ auf das zweite Hinterrad (physics.md a, "RR gets it twice").
        // Hier symmetrisch, damit links und rechts gleich fahren.
        float scale = kBaseGrip;
        if (!w.front) {
            const float hb_in = handbrake > kHandbrakeBoostAbove ? handbrake + 0.5f : handbrake;
            float assist = 1 + pitch_term;
            if (!(hb_in > 0.5f && car_slip < kAssistHandbrakeSlip))
                assist += std::min(kAssistCap,
                                   (info_.rear_assist_base + info_.rear_assist_gain) * (speed() / kAssistSpeed) * car_slip);
            scale *= (assist - 1) * handbrake_ramp_ + 1;
        }
        w.grip_scale = scale;
        const float limit_static = tire.static_friction * scale * w.load;   // 0x587830 (Belag 1.0, 0x6ef2f4)
        const float limit_slide = tire.sliding_friction * scale * w.load;   // 0x587330 (Belag 1.0, 0x6ef2f8)

        // Bremsmomente (0x4774a0, 0x587330).
        const float share = info_.brakes.front_share;
        const float brake_in = 2 * (w.front ? share : 1 - share) * brake;
        float hb_in = w.front ? 0.0f : handbrake;  // Tabelle 0x6ffe28: vorn 0, hinten 1
        if (hb_in > kHandbrakeBoostAbove) hb_in += 0.5f;
        const float brake_torque = info_.brakes.brake_torque * kBrakeFactor * brake_in +
                                   info_.brakes.handbrake_torque * kHandbrakeFactor * hb_in;
        const float drive_torque = axle_torque * w.drive_share;

        // Effektive Trägheit: Rad plus über die Übersetzung gespiegelter Motor (vermutet).
        const float inertia =
            kWheelInertia + (w.drive_share > 0 ? e.inertia * ratio_now * ratio_now * engaged * w.drive_share : 0.0f);
        const float omega = (v_long + w.slip_speed) / r;

        // Wheel::LockTest 0x587220: blockiert, wenn 1.2 * Bremsmoment > Radius * Gleitgrenze.
        w.locked = brake_torque > 0 && brake_torque * kLockFactor > r * limit_slide;
        if (w.locked) w.slip_speed = -v_long;
        w.sliding = w.locked || std::fabs(w.slip_speed) > kSlideSpeed;

        float fx, fy;
        if (w.sliding) {
            // Gleitzweig 0x587330: Gleitgrenze entlang des Schlupfvektors (r*omega - v, v_quer).
            const float mag = std::max(kSlideFloor, std::sqrt(w.slip_speed * w.slip_speed + v_lat * v_lat));
            fx = limit_slide * w.slip_speed / mag;
            fy = -limit_slide * v_lat / mag;
            w.grip_use = 1;
            w.slip_angle = std::atan2(v_lat, std::max(std::fabs(v_long), kSlipFloorSpeed));
            if (!w.locked) {
                const float brake_dir = omega > 0 ? -1.0f : (omega < 0 ? 1.0f : 0.0f);
                const float net = (drive_torque + brake_dir * brake_torque) / r - fx;
                const float before = w.slip_speed;
                w.slip_speed += dt * r * r / inertia * net;
                if (before * w.slip_speed < 0) w.slip_speed = 0;  // nicht über Null hinaus schwingen
            }
        } else {
            // Haftzweig: Längskraft = Moment / Radius, Seitenkraft aus den Tabellen.
            const float ramp = clamp(v_long / kBrakeRampSpeed, -1, 1);
            fx = drive_torque / r - brake_torque / r * ramp - kRolling * w.load * ramp;
            w.slip_angle = std::atan2(v_lat, std::max(std::fabs(v_long), kSlipFloorSpeed));
            fy = -sign(v_lat) * lateral_force(std::fabs(w.slip_angle), w.load, tire);
            // Reibkreis 0x587830: positive Antriebskraft zählt 1.5-fach; wird gekürzt, bleibt der Faktor drin.
            const bool boost = drive_torque > 0 && fx > 0;
            const float fx_test = boost ? fx * kDriveBoost : fx;
            const float mag = std::sqrt(fx_test * fx_test + fy * fy);
            const float wanted = fx;
            if (mag > limit_static) {
                const float k = limit_static / mag;
                fx = fx_test * k;
                fy *= k;
            }
            if (std::fabs(wanted) > std::fabs(fx) && wanted * fx >= 0) {
                // Überschüssiges Moment dreht das Rad hoch bzw. runter (vermutet, ersetzt die Radintegration).
                w.slip_speed += dt * r * r / inertia * (wanted - fx);
            } else {
                w.slip_speed *= std::max(0.0f, 1 - kSlipRelax * dt);
            }
            w.grip_use = limit_static > 0 ? std::min(1.0f, mag / limit_static) : 0.0f;
        }
        w.slip_speed = clamp(w.slip_speed, -60.0f, 60.0f);
        w.force_x = fx * cs - fy * sn;
        w.force_y = fx * sn + fy * cs;
        fx_sum += w.force_x;
        fy_sum += w.force_y;
        torque += wi.position.x * w.force_y - wi.position.y * w.force_x;
        w.spin_angle = wrap_angle(w.spin_angle + omega * dt);
    }

    // Gierbegrenzung body+0x1e0 = phys+0x288 (0x585410); physics.md nennt es eine Grenze des Giermoments.
    if (info_.yaw_limit > 0) torque = clamp(torque, -info_.yaw_limit, info_.yaw_limit);

    // --- Integration (halbimplizit wie 0x46aa40, dort explizit Euler je Teilschritt) ---
    float ax = (fx_sum * cos_h - fy_sum * sin_h) / m;
    float ay = (fx_sum * sin_h + fy_sum * cos_h) / m;
    if (grounded_) {
        // Hangabtrieb: waagrechter Anteil von g in der Bodenebene.
        ax += kGravity * ground_normal_.z * ground_normal_.x;
        ay += kGravity * ground_normal_.z * ground_normal_.y;
    }
    // Luftwiderstand k * v² mit k = phys+0x260 (accel.md §1.4: Stock phys+0x290 = 0, die Portierung nutzt 0x260; vermutet).
    const float v = speed();
    ax -= info_.drag * v * velocity_.x / m;
    ay -= info_.drag * v * velocity_.y / m;

    const float a_long = fx_sum / m, a_lat = fy_sum / m;
    const float f = std::min(1.0f, dt / kAccelFilter);
    accel_long_ += (a_long - accel_long_) * f;
    accel_lat_ += (a_lat - accel_lat_) * f;

    velocity_.x += ax * dt;
    velocity_.y += ay * dt;
    if (grounded_) yaw_rate_ += torque / info_.inertia.z * dt;
    heading_ = wrap_angle(heading_ + yaw_rate_ * dt);

    const Vec3 previous = position_;
    position_.x += velocity_.x * dt;
    position_.y += velocity_.y * dt;
    follow_ground(previous, dt);
}

void Vehicle::follow_ground(Vec3 previous, float dt) {
    const float cos_h = std::cos(heading_), sin_h = std::sin(heading_);
    const Vec3 fh = {cos_h, sin_h, 0}, lh = {-sin_h, cos_h, 0};
    const float contact_z = position_.z - ride_height_;

    float heights[4] = {};
    bool has[4] = {};
    bool blocked = false;
    Vec3 wall_normal = {};
    for (size_t i = 0; i < 4; ++i) {
        const Vec3 local = info_.wheels[i].position;
        const Vec3 p = position_ + fh * local.x + lh * local.y;
        GroundHit hit;
        if (ground_.query({p.x, p.y, contact_z + kProbeUp}, hit)) {
            if (hit.is_wall) {
                blocked = true;
                wall_normal = hit.normal;
            } else {
                has[i] = true;
                heights[i] = hit.height;
            }
        }
        wheels_[i].contact = {p.x, p.y, has[i] ? hit.height : contact_z};
    }
    // Steile Bodenfläche (GroundHit::is_wall, eigene Regel des Kollisionsmoduls): Die echten Wände (Flag 2) löst
    // der Aufrufer über resolve_contact. Hier nur zurück auf die alte Stelle, wenn das Auto in den Hang hinein fährt.
    // Fährt es davon weg (bergab über eine steile Kante), zählt das Rad als ohne Boden; sonst bliebe das Auto
    // für immer an der alten Stelle stehen (Integration, TRACKB1001 bei (1414, -925)).
    Vec3 n = {wall_normal.x, wall_normal.y, 0};
    const float len = std::sqrt(dot(n, n));
    if (len > 0.1f) n = n * (1 / len);
    const float into = velocity_.x * n.x + velocity_.y * n.y;
    if (blocked && grounded_ && len > 0.1f && into < 0) {
        position_.x = previous.x;
        position_.y = previous.y;
        velocity_.x -= into * n.x * 1.2f;
        velocity_.y -= into * n.y * 1.2f;
        yaw_rate_ *= 0.5f;
        update_orientation();
        return;
    }

    // Ebene aus den Radhöhen; fehlende Räder übernehmen die Höhe des Gegenübers.
    float front = 0, rear = 0, left = 0, right = 0;
    int nf = 0, nr = 0, nl = 0, nrt = 0;
    for (size_t i = 0; i < 4; ++i) {
        wheels_[i].grounded = false;
        if (!has[i]) continue;
        if (wheels_[i].front) front += heights[i], ++nf;
        else rear += heights[i], ++nr;
        if (wheels_[i].left) left += heights[i], ++nl;
        else right += heights[i], ++nrt;
    }
    const int count = nf + nr;
    if (count == 0) {
        // Kein Boden: frei fallen.
        grounded_ = false;
        vertical_speed_ -= kGravity * dt;
        position_.z += vertical_speed_ * dt;
        update_orientation();
        return;
    }
    if (nf) front /= static_cast<float>(nf);
    if (nr) rear /= static_cast<float>(nr);
    if (nl) left /= static_cast<float>(nl);
    if (nrt) right /= static_cast<float>(nrt);
    if (!nf) front = rear;
    if (!nr) rear = front;
    if (!nl) left = right;
    if (!nrt) right = left;

    const float ground_center = rear + (front - rear) * (0 - rear_x_) / (front_x_ - rear_x_);
    const float target = ground_center + ride_height_;
    if (!grounded_) vertical_speed_ -= kGravity * dt;
    const float predicted = position_.z + vertical_speed_ * dt;
    if (predicted <= target + kGroundSnap) {
        vertical_speed_ = grounded_ ? (target - position_.z) / dt : 0.0f;  // Landung verliert die Fallgeschwindigkeit
        position_.z = target;
        grounded_ = true;
        slope_long_ = front - rear;
        slope_lat_ = left - right;
        for (size_t i = 0; i < 4; ++i) wheels_[i].grounded = has[i];
    } else {
        position_.z = predicted;
        grounded_ = false;
    }
    update_orientation();
}

void Vehicle::update_orientation() {
    const float cos_h = std::cos(heading_), sin_h = std::sin(heading_);
    const Vec3 fh = {cos_h, sin_h, 0}, lh = {-sin_h, cos_h, 0};
    const Vec3 f = normalize(fh * (front_x_ - rear_x_) + Vec3{0, 0, slope_long_});
    const Vec3 l = normalize(lh * track_ + Vec3{0, 0, slope_lat_});
    up_ = normalize(cross(f, l));
    forward_ = f;
    left_ = cross(up_, forward_);
    if (grounded_) ground_normal_ = up_;
}

Mat4 Vehicle::world_matrix() const {
    Mat4 m = Mat4::identity();
    const Vec3 rows[3] = {forward_, left_, up_};
    for (int r = 0; r < 3; ++r) {
        m.m[r][0] = rows[r].x;
        m.m[r][1] = rows[r].y;
        m.m[r][2] = rows[r].z;
    }
    m.m[3][0] = position_.x;
    m.m[3][1] = position_.y;
    m.m[3][2] = position_.z;
    return m;
}

}  // namespace nfsu
