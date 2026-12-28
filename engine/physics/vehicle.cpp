#include "physics/vehicle.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/sim_math.h"
#include "core/xorshift.h"
#include "physics/assists.h"
#include "physics/dynamics_tables.h"
#include "physics/surface_table.h"

// Nachbau des PhysicsMover von Speed.exe 1.4. Jede Funktion nennt ihre Originaladresse(n). Konstanten stehen
// mit Fundort im Speicherabbild daneben. Was der Code des Originals nicht hergibt, ist als
// "vermutet" markiert und in docs/module-dynamics.md aufgelistet.

namespace nfsu {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 6.28318531f;        // 0x6cc978
constexpr float kRadPerSecToRpm = 9.5493f;   // 0x6ccb78
constexpr float kRpmToRadPerSec = 0.10472f;  // 0x6ccab4
constexpr float kMph = 2.237f;               // 0x6cc9f0
constexpr float kRadToDeg = 57.2958f;        // 0x6cc9f4
constexpr float kGravity = 9.8f;             // 0x7000ac (RigidBody 0x585810), 0x6ccce0 (0x477100)

// RigidBody (0x584cd0, 0x584e30, 0x585410, 0x585810)
constexpr float kForceClamp = 1200.0f;         // 0x6b5b44: je Kraftbeitrag
constexpr float kTorqueClamp = 100.0f;         // 0x6b5b48: je Momentbeitrag
constexpr float kImpulseClamp = 1000.0f;       // 0x6b5b4c
constexpr float kAngularImpulseClamp = 10.0f;  // 0x6b5b50
constexpr float kRestSpeed = 4.0f;             // 0x6b5b6c
constexpr float kRestSpin = 2.0f;              // 0x6b5b70
constexpr float kRestRise = 0.1f;              // 0x6b5b7c
constexpr float kRestFall = 10.0f;             // 0x6b5b80
constexpr float kRestDampLinear = 8.0f;        // 0x6b5b74
constexpr float kRestDampAngular = 2.0f;       // 0x6b5b78
constexpr float kMaxSpeed = 200.0f;            // 0x6f0904
constexpr float kMaxSpin = 250.0f;             // 0x6b5b88

// PhysicsMover 0x4774a0, 0x477100, 0x4773f0
constexpr float kBaseGrip = 0.85f;        // 0x6ffdd8
constexpr float kDragNitroKick = 0.5f;    // 0x70002c: Sekunden nach dem Zünden (Engine+0x88)
constexpr float kDragNitroGrip = 0.6f;    // 0x6b7120
constexpr float kDragNitroTorque = 1.5f;  // 0x6b7238
constexpr float kDragPitchGain = 1.5f;    // 0x6ffe58
constexpr float kDragPitchMax = 4.0f;     // 0x6ffe5c, mit Nitro 0x6ffe64 = 7
constexpr float kDragPitchMaxNitro = 7.0f;
constexpr float kDragPitchMin = -3.0f;  // 0x6ffe60 / 0x6ffe68
// Über-Auto aufrichten (level_boosted, eigene Werte): freies Rollen und Nicken am Boden 15 Grad, Feder 16 1/s², Dämpfer
// 8 1/s (Eigenfrequenz 4 rad/s, aperiodisch).
constexpr float kLevelFreeRoll = 0.262f;
constexpr float kLevelStiffness = 16.0f;
constexpr float kLevelDamping = 8.0f;
constexpr float kDragPitchSlipDeg = 5.0f;                   // 0x6b712c
constexpr float kAssistCap = 0.35f;                         // 0x6ffdd4
constexpr float kAssistSpeed = 30.0f;                       // 0x4773f0
constexpr float kAssistHandbrake = 0.5f;                    // 0x6ffddc
constexpr float kAssistHandbrakeSlip = 20.0f * 0.0174533f;  // 0x6ffde0 * 0x6cca50
constexpr float kAssistMinSpeed = 1.0f;                     // 0x6b72dc
constexpr float kRampUp = 1.0f;                             // 0x6b70fc
constexpr float kRampDown = 20.0f;                          // 0x6b7100
constexpr float kRampMin = 0.5f;                            // 0x6b7104
constexpr float kHandbrakeRear[4] = {0, 0, 1, 1};           // 0x6ffe28
constexpr float kPedalCleanup = 0.5f;                       // 0x6cc7dc
constexpr float kBurnoutThrottle = 0.8f;                    // 0x6cc95c
constexpr float kBurnoutSpeedMph = 10.0f;                   // 0x6cca94
constexpr float kBurnoutBrake = 0.05f;                      // 0x6cc964
constexpr float kWheelInertia = 0.01f;                      // 0x6f076c
constexpr float kRestThrottle = 0.3f;                       // 0x6cc7b4 (0x47773d)
constexpr float kRestPitch = 0.15f;                         // 0x6b711c (0x47775b)
constexpr float kHoldThrottle = 0.5f;                       // 0x6cc7dc (0x477e5a)
constexpr float kHoldReleaseMin = 0.4f;                     // 0x6b7114
constexpr float kHoldReleaseMax = 0.55f;                    // 0x6b7118

// Wheel 0x586f10, 0x587170, 0x587220, 0x587330, 0x587740, 0x587830, 0x586da0
constexpr float kAlignGain = 4.0f;           // 0x6cc908
constexpr float kAlignOffset = 3.0f;         // 0x6cc7ac
constexpr float kAlignMin = 0.3f;            // 0x6cc7b4
constexpr float kWheelDrag = 0.002f;         // 0x6b5b34, mal Rollwiderstand des Belags (surface_table)
constexpr float kMinStep = 0.001f;           // 0x6cc8bc
constexpr float kSlideSpeed = 0.5f;          // 0x6f0780
constexpr float kBrakeFactor = 4.0f;         // 0x6f0784
constexpr float kHandbrakeFactor = 10.0f;    // 0x6f0788
constexpr float kLockFactor = 1.2f;          // 0x6f078c
constexpr float kLockSpin = 0.1f;            // 0x6f0790
constexpr float kAntiLock = 0.15f;           // 0x6cca10
constexpr float kDriveBoost = 1.5f;          // 0x6f0878
constexpr float kLateralLoad = 0.8f;         // 0x6f0870
constexpr float kLateralGain = 2.5f;         // 0x6f086c
constexpr float kSlideDrag = 0.5f;           // 0x6cc7dc (0x587830)
constexpr float kWheelAngleWrap = 628.318f;  // 0x6ccbc8
constexpr float kSpinEpsilon = 1e-5f;        // 0x6ccb7c

// Aerodynamics 0x462f90
constexpr float kCoastDrag = 2.0f;        // 0x7000ec: drag factor with the throttle closed, 1 at full throttle
constexpr float kCoastArm = -0.1f;        // 0x7000f0: height of the drag force with the throttle closed (m)
constexpr float kAirFrontShare = 0.4f;    // 0x6cca20: airborne downforce on the front point
constexpr float kAirRearShare = 0.41f;    // 0x6ccc94: airborne downforce on the rear point
constexpr float kAeroGrounded = 0.5f;     // 0x6cc7dc: from two wheels on the ground
constexpr float kAeroMinSpeed = 0.0001f;  // 0x6ccab0

// Suspension 0x588580, 0x588ab0
constexpr float kNoGroundCos = 0.001f;   // 0x6cc8bc
constexpr float kNoGround = -100.0f;     // 0x6ccd64
constexpr float kRateMinStep = 0.0001f;  // 0x6ccab0
constexpr float kBottomOut = 0.2f;       // 0x6f073c

// Engine 0x46cff0, 0x46ca90
constexpr float kTorqueBoost = 1.05f;     // 0x700024, nur mit Engine+0x74 = Datensatz+0xd8 (bei allen Autos 0)
constexpr float kLimiterMargin = 50.0f;   // 0x6b7214
constexpr float kLimiterBrake = 4.0f;     // 0x6b7210
constexpr float kNeutralBrake = 0.85f;    // 0x6b723c
constexpr float kFreeEngineBrake = 0.4f;  // 0x6cca20, without stability control

// DriveTrain 0x46db60, 0x46dfa0, 0x46e020, 0x46e270, 0x46e360, 0x46e440, 0x46e540, 0x46e580, 0x46e5b0
constexpr float kClutchRate[4] = {-3.0f, 0.0f, 1.5f, 0.0f};  // 0x700034 je Zustand
constexpr float kClutchSlipClamp = 300.0f;                   // 0x6fff28
constexpr float kClutchFlipRpm = 2000.0f;                    // 0x6ccaa4
constexpr float kClutchFlip = 0.3f;                          // 0x6b7248
constexpr float kDiffLock = 0.35f;                           // 0x700044
constexpr float kLockRange = 50.0f;                          // 0x700070
constexpr float kEnginePull = 0.04f;                         // 0x6ccc1c
constexpr float kIdleThrottle = 0.3f;                        // 0x6cc7b4
constexpr float kDriveThrottle = 0.2f;                       // 0x6cc960
constexpr float kEngagedScale = 0.7f;                        // 0x6cca04
constexpr float kSplitMin = 0.001f;                          // 0x6cc8bc
constexpr float kSplitMax = 0.999f;                          // 0x6cc96c
constexpr float kSyncAverageMph = 40.0f;                     // 0x6ccb50
constexpr float kShiftScanStep = 50.0f;                      // 0x6b7244
constexpr float kShiftFallback = 100.0f;                     // 0x6cc9f8
constexpr float kDownShiftMargin = 200.0f;                   // 0x6ccb70
constexpr float kUpOffsetMin = -100.0f;                      // 0x6fff30 -> DriveTrain+0xc8 (0x46d45d)
constexpr float kUpShiftSlip = 4.0f;                         // 0x6cc908

// Pedale 0x461a60
constexpr float kReverseLatchBrake = 0.6f;    // 0x6cca0c
constexpr float kClutchHoldHandbrake = 0.6f;  // 0x6cca0c (0x4617a6)
constexpr float kForwardSpeed = 0.5f;         // 0x7003a4
constexpr float kReverseFast = -30.0f;        // 0x7003a8
constexpr float kReverseLatchSpeed = -2.0f;   // 0x7003ac
constexpr float kResetGraceTime = 0.1f;       // 0x6b7c00 (Car::UpdateResetState 0x42a530)
constexpr float kCrashImpulse = 30.0f;        // 0x6b72bc (SpecialCamCaller 0x465d00)

float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

// Atan2ToAngle16 0x564db0 mit der Faltung aus 0x587330/0x587830: Winkel der Geschwindigkeit gegen die Radachse,
// bei Rückwärtsfahrt um pi gedreht, Ergebnis in (-pi, pi].
float folded_slip_angle(float v_long, float v_lat) {
    float a = sim::atan2(v_lat, v_long);
    if (a < 0) a += kTwoPi;  // Angle16 ist vorzeichenlos
    if (a > kPi) a -= kTwoPi;
    if (v_long < 0) {
        a += kPi;
        if (a > kPi) a -= kTwoPi;
    }
    return a;
}

float wrap_pi(float a) {
    while (a > kPi) a -= kTwoPi;
    while (a <= -kPi) a += kTwoPi;
    return a;
}

// RigidBody::AddClampedForceAt 0x584cd0: Kraft und Moment r x F je Beitrag auf 1200 bzw. 100 begrenzt.
void add_force_at(Vec3& force, Vec3& torque, Vec3 f, Vec3 r) {
    const float fl = length(f);
    if (fl > kForceClamp) f = f * (kForceClamp / fl);
    force = force + f;
    Vec3 t = cross(r, f);
    const float tl = length(t);
    if (tl > kTorqueClamp) t = t * (kTorqueClamp / tl);
    torque = torque + t;
}

// 3x3-Inverse wie 0x565060 (Adjunkte durch Determinante).
void invert3(const float m[3][3], float out[3][3]) {
    const float c00 = m[1][1] * m[2][2] - m[2][1] * m[1][2];
    const float c01 = m[1][0] * m[2][2] - m[2][0] * m[1][2];
    const float c02 = m[1][0] * m[2][1] - m[2][0] * m[1][1];
    const float inv = 1.0f / (m[0][0] * c00 - m[0][1] * c01 + m[0][2] * c02);
    out[0][0] = c00 * inv;
    out[0][1] = -(m[0][1] * m[2][2] - m[2][1] * m[0][2]) * inv;
    out[0][2] = (m[0][1] * m[1][2] - m[1][1] * m[0][2]) * inv;
    out[1][0] = -c01 * inv;
    out[1][1] = (m[0][0] * m[2][2] - m[2][0] * m[0][2]) * inv;
    out[1][2] = -(m[0][0] * m[1][2] - m[1][0] * m[0][2]) * inv;
    out[2][0] = c02 * inv;
    out[2][1] = -(m[0][0] * m[2][1] - m[2][0] * m[0][1]) * inv;
    out[2][2] = (m[0][0] * m[1][1] - m[1][0] * m[0][1]) * inv;
}

}  // namespace

float axle_share(float omega_a, float omega_b, bool both_in_contact, int pulse_count) {
    const float p = both_in_contact ? kDiffLock : 0.5f;
    if (pulse_count == 1) return 1.0f - p;
    if (pulse_count == 2) return p;
    const float sum = omega_a + omega_b;
    if (!(std::fabs(sum) > kSpinEpsilon)) return 0.5f;
    const float s = omega_b / sum;
    if (s < p) return 1.0f - kDiffLock * 0.5f;
    if (1.0f - p < s) return kDiffLock * 0.5f;
    return s;
}

// Leistungsklasse (RideInfo::RebuildPhysicsInfo 0x57f2b0, MakeAccelerationTable 0x581b30)
constexpr int kAccelSteps = 75;               // 0x581c28: Zwischentabelle 0x78efa8
constexpr float kAccelSpeedStep = 1.341082f;  // 0x6ba014 = 0x6b5bd4 (3 mph)
constexpr float kAccelSpeedMax = 98.346f;     // 0x6ba018
constexpr float kHundredMph = 44.702728f;     // 0x6ccc60
constexpr int kRideAccelPoints = 64;          // RideInfo+0x410, Konstruktor 0x417510 (Tabelle ab +0x310)
constexpr float kClassThreshold[4] = {0.0f, 280.0f, 390.0f, 500.0f};  // 0x6b5bd8

// Startimpuls (Wheel::LaunchPulseAndShiftGrip 0x479640)
constexpr float kPulseMaxMph = 15.0f;           // 0x6fff00
constexpr float kPulseLoadShare = 1.0f / 3.0f;  // 0x6cc7bc / 0x6ffefc
constexpr float kPulseMinSlip = 0.5f;           // 0x6cc7dc
constexpr float kPulseCountBase = 1.5f;         // 0x6ccc0c
constexpr int kPulseCountScale = 6;             // 0x6fff08
constexpr float kPulsePeriod = 0.5f;            // 0x6fff04
constexpr float kPulseMaxYaw = 0.3f;            // 0x6ffef4
constexpr float kPulseSpinSlip = 2.5f;          // 0x6ffef0
constexpr float kPulseCalmTime = 1.0f;          // 0x6ffef8
constexpr float kPulseBaseScale = 1.0f;         // 0x6ffeec: Faktor auf alle Räder, im Abbild 1
// PairTable 0x705e44 (Daten 0x6ffebc): stärkster Schlupf in m/s -> Griff der gepulsten Räder.
constexpr float kPulseGripPts[6][2] = {{0.0f, 1.0f},    {5.0f, 0.8f},   {9.0f, 0.9f},
                                       {12.6f, 0.833f}, {17.1f, 0.72f}, {25.0f, 0.65f}};
constexpr dyn::PairTable kPulseGrip{6, kPulseGripPts};

// Leistungsklasse 0..3 (RideInfo+0x424, 0 = schnellste) wie am Ende von RebuildPhysicsInfo 0x57f2b0.
// MakeAccelerationTable 0x581b30: Beschleunigung über die Geschwindigkeit in Schritten von 3 mph, je Schritt
// höchstens ein Gangwechsel, sobald die Drehzahl die Schaltdrehzahl 0x46d1c0 erreicht (die Drehzahl des Schritts
// bleibt die des alten Gangs); der letzte gerechnete Wert wird mit genullt (rep stosd ab Index n - 1). Danach
// auf 64 Punkte über 0..98.3 m/s umgetastet. Die Klasse integriert (Beschleunigung - Luftwiderstand k v² / m) bis
// der Widerstand gewinnt und vergleicht mit 0x6b5bd8. Verkehrsautos (Datensatz+0xc54 != 0) haben Klasse 3.
// Upgrades und die Drift/Drag-Anpassungen davor (Tuningzeilen) fehlen: Serienauto im Straßenrennen.
PerformanceMeasure measure_performance(const CarInfo& info, const std::array<float, 9>& torque,
                                       const std::array<float, 10>& up_rpm) {
    PerformanceMeasure out;
    if (!info.tuner) return out;
    const TransmissionInfo& t = info.transmission;
    const float split = t.rear_drive_split;                                                       // phys+0x1c0
    const float radius = split * info.wheels[2].radius + (1.0f - split) * info.wheels[0].radius;  // +0x80, +0x20
    const float inv_radius = 1.0f / radius;
    const float final_drive = (1.0f - split) * t.final_drive_front + split * t.final_drive_rear;
    const dyn::UniformTable curve{9, info.engine.idle_rpm, info.engine.max_rpm, torque.data()};

    std::array<float, kAccelSteps> accel{};
    int count = 0;
    int gear = 2;
    float speed = 0;
    do {
        const float rpm = inv_radius * speed * t.ratios[size_t(gear)] * final_drive * kRadPerSecToRpm;
        if (!(rpm < up_rpm[size_t(gear)])) {
            ++gear;
            if (gear >= t.gear_count + 2) break;
        }
        accel[size_t(count++)] = curve(rpm) * t.ratios[size_t(gear)] * final_drive * inv_radius / info.mass;
        speed += kAccelSpeedStep;
    } while (count < kAccelSteps);
    for (int i = std::max(count - 1, 0); i < kAccelSteps; ++i) accel[size_t(i)] = 0;

    const dyn::UniformTable sampled{kAccelSteps, 0.0f, kAccelSpeedMax, accel.data()};
    std::array<float, kRideAccelPoints> ride{};
    for (int i = 0; i < kRideAccelPoints; ++i)
        ride[size_t(i)] = sampled(kAccelSpeedMax * float(i) / float(kRideAccelPoints - 1));
    const dyn::UniformTable table{kRideAccelPoints, 0.0f, kAccelSpeedMax, ride.data()};

    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): feste Schritte, das Ergebnis hängt an dieser Summe
    for (float v = 0; v < kAccelSpeedMax; v += kAccelSpeedStep) {
        const float a = table(v);
        const float drag = v * info.drag * v / info.mass;  // ride+0x2c0 = phys+0x260, ride+0x170 = phys+0x110
        out.top_speed = v;  // RideInfo::GetTheoreticalTopSpeed 0x580240 walks the same steps
        if (a < drag) break;
        const float gain = (a - drag) * kAccelSpeedStep;
        out.value += gain;
        if (v < kHundredMph) out.to_100_mph += gain;
    }
    for (int i = 3; i >= 0; --i) {
        if (!(kClassThreshold[i] < out.value)) continue;
        out.car_class = 3 - i;
        break;
    }
    return out;  // ponytail: ohne Treffer bleibt im Spiel der alte Wert (0xff); Klasse 3 als Rückfall
}

// ---------------------------------------------------------------------------------------------------------------
// Aufbau

// PhysicsMover::PhysicsMover 0x476840, Wheel::Wheel 0x5868e0, Suspension::Suspension 0x5883e0,
// Engine::Engine 0x46c7c0, DriveTrain::DriveTrain 0x46d390, RigidBody::SetMassInertia 0x584b10.
Vehicle::Vehicle(const CarInfo& info, const GroundSource& ground) : info_(info), ground_(ground) {
    torque_curve_ = info_.effective_torque();
    const TransmissionInfo& t = info_.transmission;
    if (!(info_.mass > 0) || t.gear_count < 1 || t.gear_count > 6)
        throw std::runtime_error("Auto " + info_.name + ": Masse oder Gangzahl unplausibel");

    // Collision body: the hull of the game files around the centre of mass, else a box of the dimensions.
    const Vec3 axes[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    if (info_.hull) {
        hull_ = std::make_shared<const ConvexHull>(info_.hull->placed(axes, info_.cg_offset * -1.0f));
    } else {
        const Vec3 half = {info_.dimensions.x * 0.5f, info_.dimensions.y * 0.5f,
                           std::max(info_.dimensions.z, 0.5f) * 0.5f};
        const Vec3 cg = info_.cg_offset;
        hull_ = std::make_shared<const ConvexHull>(
            ConvexHull::box({-half.x - cg.x, -half.y - cg.y, -half.z}, {half.x - cg.x, half.y - cg.y, half.z}));
    }

    // Körper: Masse phys+0x110, Inverse der Trägheit phys+0x120 (body+0x150) und dieselbe mit Izz * phys+0x160
    // (body+0x190, gilt mit Bodenkontakt).
    body_.mass = info_.mass;
    body_.inv_mass = 1.0f / info_.mass;
    float inertia[3][3];
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) inertia[r][c] = info_.inertia_matrix[static_cast<size_t>(r * 4 + c)];
    invert3(inertia, body_.inv_inertia);
    inertia[2][2] *= info_.ground_yaw_inertia;
    invert3(inertia, body_.inv_inertia_ground);

    // Räder 0..3 in Datenreihenfolge (+x+y, +x-y, -x-y, -x+y). Reifen und Feder: phys+0xd0/+0x170 + (i/2)*0x20.
    for (size_t i = 0; i < 4; ++i) {
        Wheel& w = w_[i];
        const CarWheelInfo& wi = info_.wheels[i];
        w.radius = wi.radius;
        w.inertia = kWheelInertia;
        w.axle = i < 2 ? 0 : 1;
        w.partner = static_cast<int>(i ^ 1u);  // 0x476840: Paare (0, 1) und (2, 3)
        w.steer_index = i < 2 ? static_cast<int>(i) : -1;
        WheelState& v = view_[i];
        v.front = wi.position.x > 0;
        v.left = wi.position.y > 0;
        v.drive_share = 0.5f * (i < 2 ? 1 - t.rear_drive_split : t.rear_drive_split);
    }

    // Antriebsstrang: Zeile der Antriebsart (0x476840 über phys+0x1c0), Schalttabelle 0x46d1c0.
    const float split = t.rear_drive_split;
    drivetrain_.row = dyn::kDriveRows[split < 0.2f ? 0 : (split <= 0.8f ? 1 : 2)];
    const EngineInfo& e = info_.engine;
    const dyn::UniformTable curve{9, e.idle_rpm, e.max_rpm, torque_curve_.data()};
    const int n = t.gear_count;
    drivetrain_.up_rpm[1] = (e.redline_rpm - e.idle_rpm) * t.launch_fraction + e.idle_rpm;
    for (int g = 2; g < n + 1; ++g) {
        const float r = t.ratios[static_cast<size_t>(g)];
        const float r_next = t.ratios[static_cast<size_t>(g + 1)];
        // 0x46d1c0 mit [0x700030] = 1: ab (idle + redline) / 2 in 50er-Schritten bis zum ersten Punkt, an dem das
        // Radmoment im nächsten Gang größer ist; ohne Treffer redline - 100.
        float x = (e.redline_rpm + e.idle_rpm) * 0.5f;
        bool found = false;
        while (x < e.redline_rpm) {
            const float here = curve(x);
            float next = 0;
            if (std::fabs(r) > kSpinEpsilon) {
                const float k = 1.0f / r;
                next = curve(k * x * r_next) * k * r_next;
            }
            if (here < next) {
                found = true;
                break;
            }
            x += kShiftScanStep;
        }
        if (!found) x = e.redline_rpm - kShiftFallback;
        drivetrain_.up_rpm[static_cast<size_t>(g)] = x;
        drivetrain_.down_rpm[static_cast<size_t>(g + 1)] = std::fabs(r) > kSpinEpsilon ? (r_next / r) * x : 0.0f;
    }
    drivetrain_.up_rpm[static_cast<size_t>(n + 1)] = e.redline_rpm;
    measure_ = measure_performance(info_, torque_curve_, drivetrain_.up_rpm);  // vor dem Faktor auf Eintrag 1
    drivetrain_.up_rpm[1] *= drivetrain_.row[23];                              // 0x46d390: [+0x84] *= Zeile[+0x5c]
    // Zufallsstand je Auto fest (Original: globaler Zustand DAT_007361f8+0x2d0), damit Läufe wiederholbar sind.
    uint32_t seed = 0x2d0;
    for (char ch : info_.name) seed = seed * 33u + static_cast<unsigned char>(ch);
    rng_ = seed;
    random_offsets();

    reset({0, 0, 0}, 0);
}

// DriveTrain 0x46d760: Schaltpunkte zufällig verschieben, Bereiche +0xc8..+0xd4 (Vorgabe [-100, 0] aus
// 0x6fff30/0x6b71ec.., im Drag je nach Können der KI).
void Vehicle::random_offsets() {
    drivetrain_.up_offset = random_range(offset_range_[0], offset_range_[1]);
    drivetrain_.down_offset = random_range(offset_range_[2], offset_range_[3]);
}

// Xorshift wie 0x46d760 und 0x564a80 (dort mit dem globalen Zustand 0x6f227c): (u mod 0x7fffffff) * 4.65661e-10.
float Vehicle::random_range(float lo, float hi) {
    const uint32_t u = xorshift_next(rng_);
    return static_cast<float>(u % 0x7fffffffu) * 4.65661e-10f * (hi - lo) + lo;  // 0x6b5e7c
}

// PhysicsMover 0x477e09..0x477f1b, nach jedem Teilschritt in den Spielzuständen 2 und 3. Uhr in Ticks wie
// [0x73ad24]. Freigabe: Dauer = ftol((0.4 + Zufall * 0.15) * 4000 + 0.5) (0x6b7114, 0x6b7118, 0x564a80).
void Vehicle::pre_race_hold() {
    StartHold& s = hold_;
    if (s.duration < ticks() - s.since) s.held = true;  // 0x477e21..0x477e49 (fcompp: Dauer < vergangen)
    // 0x477e54..0x477e65: FCOMP throttle, 0.5; TEST AH,0x41; JNZ 0x477eec. C0 or C3 set means throttle <= 0.5:
    // pressed and held. Above that the release fires when +0x69 and +0x6c allow it.
    if (throttle_ <= kHoldThrottle) {
        s.pressed = true;
        s.held = true;
    } else if (s.pressed && s.releases != 0) {
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): ftol(x + 0.5) wie im Original, nie negativ
        s.duration = static_cast<int64_t>(random_range(kHoldReleaseMin, kHoldReleaseMax) * 4000.0f + 0.5f);
        s.since = ticks();
        s.held = false;
        --s.releases;
        s.pressed = false;
    }
    if (s.held) body_.momentum = Vec3{};
}

void Vehicle::set_shift_offsets(float up_lo, float up_hi, float down_lo, float down_hi) {
    offset_range_[0] = up_lo;
    offset_range_[1] = up_hi;
    offset_range_[2] = down_lo;
    offset_range_[3] = down_hi;
    random_offsets();  // 0x46d436: gilt ab dem Aufbau
}

void Vehicle::set_start_line(bool on) {
    if (start_line_ && !on) start_released_ = true;
    start_line_ = on;
}

void Vehicle::set_drag_factors(float window, float clutch) {
    window_factor_ = window;
    clutch_factor_ = clutch;
}

float Vehicle::shift_window() const {
    const int g = drivetrain_.gear;
    if (g < 1 || g > info_.transmission.gear_count + 1) return 0;
    return drag::shift_window(measure_.car_class, g) * window_factor_;
}

// DriveTrain 0x46e940, nur im Drag und nur beim Hochschalten: Güte aus Drehzahl gegen Hochschaltdrehzahl.
void Vehicle::rate_shift(float rpm) {
    if (mode_ != DriveMode::Drag) return;
    const int g = drivetrain_.gear;
    if (g < 1 || drivetrain_.target <= g) return;
    drivetrain_.launch = drag::shift_quality(rpm, drivetrain_.up_rpm[static_cast<size_t>(g)], shift_window());
}

// Setzt das Auto auf den Boden. Entspricht ChildBody::SetPlacement 0x584b80 und PhysicsMover::InitWheelParams
// 0x4782c0 mit ruhendem CarState (Federn bei 0, Räder stehen, Motor im Leerlauf, 1. Gang).
void Vehicle::reset(Vec3 position, float heading) {
    const float c = sim::cos(heading), s = sim::sin(heading);
    body_.axis[0] = {c, s, 0};
    body_.axis[1] = {-s, c, 0};
    body_.axis[2] = {0, 0, 1};
    float ground_z = position.z;
    GroundHit hit;
    if (ground_.query(position + Vec3{0, 0, 1.0f}, hit) && !hit.is_wall) ground_z = hit.height;
    // Modellursprung so, dass die Radunterkanten den Boden berühren (Einfederung 0 = Ruhelage mit Vorspannung).
    float wheel_bottom = 0;
    for (const CarWheelInfo& wi : info_.wheels) wheel_bottom += (wi.position.z - wi.radius) * 0.25f;
    const Vec3 origin = {position.x, position.y, ground_z - wheel_bottom};
    Vec3 cg;
    to_world(info_.cg_offset, cg);
    body_.pos = origin + cg;
    body_.momentum = body_.ang_momentum = body_.vel = body_.omega = body_.force = body_.torque = Vec3{};
    body_.rest = 0;
    for (size_t i = 0; i < 4; ++i) {
        Wheel& w = w_[i];
        w.angle = w.omega = w.torque = w.avg_torque = w.fx = w.fy = w.slip = w.slip_hold = 0;
        w.x = w.x_rate = w.spring_force = 0;
        w.locked = 0;
        w.direction = 1;
        w.attach = info_.wheels[i].position - info_.cg_offset;
        w.normal = {0, 0, 1};
        w.slide_scale = 1.0f;
        w.grip_scale = 1.0f;
    }
    engine_ = Engine{};
    engine_.omega = info_.engine.idle_rpm * kRpmToRadPerSec;
    // Leerlauf (+0x38 = +0x3c = 1) und Kupplung 0 (+0x14) wie DriveTrain::DriveTrain 0x46d390. Der Konstruktor setzt
    // den Zustand +0x44 auf 2 (schließt); hier 1 (offen), weil der Stand beim GO nach dem Countdown im Spiel
    // unbekannt ist und 2 mit dem eigenen Countdown (Handbremse) schlechtere Starts gibt (SKYLINE 0-60 mph 4.65 statt
    // 4.38 s, Rennen 1102 mit 51 Rücksetzungen, Messung 02.12.2026). Die Automatik 0x46e5b0 legt den 1. Gang ein.
    drivetrain_.clutch = 0;
    drivetrain_.gear = drivetrain_.target = 1;
    drivetrain_.state = 1;
    drivetrain_.pending = 0;
    drivetrain_.last_slip_rpm = 0;
    drivetrain_.launch = 0;
    drivetrain_.hold_open = false;
    drivetrain_.foot_clutch = false;
    drivetrain_.missed_shift = 0;
    drivetrain_.engaged_rpm = 0;
    drivetrain_.idle_brake = drivetrain_.row[24];
    reset_state_ = 0;
    collision_contacts_ = 0;
    reset_timer_ = 0;
    last_collision_time_ = kNeverHit;
    boost_start_ = 0;  // die Motorhitze bleibt über ein Zurücksetzen erhalten (im Spiel offen)
    heat_.clock = time_;
    pulse_ = LaunchPulse{};
    // CarState-Reset 0x464c80: Tank nur füllen, wenn er leer ist (+0x3b0 == 0): Gesamt = Rest = ftol(s * 4000 +
    // 0.5), je Schuss s / Schüsse * 4000 (vermutet mit derselben Rundung), ohne Schüsse 0.
    if (nitro_.total == 0 && info_.nitrous_seconds > 0) {
        // NOLINTNEXTLINE(bugprone-incorrect-roundings): ftol(x + 0.5) wie im Original, nie negativ
        nitro_.total = nitro_.remaining = static_cast<int32_t>(info_.nitrous_seconds * 4000.0f + 0.5f);
        nitro_.per_shot =
            info_.nitrous_shots < 1
                ? 0
                // NOLINTNEXTLINE(bugprone-incorrect-roundings): ftol(x + 0.5) wie im Original, nie negativ
                : static_cast<int32_t>(info_.nitrous_seconds / float(info_.nitrous_shots) * 4000.0f + 0.5f);
    }
    nitro_.start = 0;
    vel_prev_ = {};
    forward_accel_ = 0;
    handbrake_ramp_ = 1;
    steering_ = Steering{};
    gear_request_ = -1;
    reverse_latch_ = false;
    throttle_ = brake_ = handbrake_ = 0;
    forward_speed_ = 0;
    h_ = 0;
    frame_setup(0);
    aux_all();
    post_step();
    refresh_state();
}

// ---------------------------------------------------------------------------------------------------------------
// Bild

// PhysicsMover::StepAndSetWheelScales 0x4774a0 (Fahrer-Teil RealDriver::Update 0x461650 davor).
void Vehicle::step(const VehicleControls& c, float dt) {
    if (!(dt > 0)) return;
    time_ += dt;
    // Car::Update 0x4264d9 calls UpdateResetState 0x42a530 before the physics, with the contacts of the frame before.
    update_reset_state();
    collision_contacts_ = 0;

    // RealDriver 0x461a60: Pedale. Unter 0.5 m/s wird die Bremse zum Rückwärtsgas und fordert R an.
    const float v = forward_speed_;
    float gas = clampf(c.throttle, 0, 1);
    const float brake_in = clampf(c.brake, 0, 1);
    handbrake_ = clampf(c.handbrake, 0, 1);
    // RealDriver::Update 0x461773..0x4617c0 (Spielerauto, kein Drag, Driftmodus oder Driftrennen): DriveTrain+0x74 =
    // Handbremse > 0.6 (0x6cca0c). Außerhalb des Drifts schreibt niemand den Wert, er bleibt 0 (Konstruktor 0x46d4a1).
    // Driftrennen fährt man allein, deshalb reicht die Rennart.
    drivetrain_.hold_open = mode_ == DriveMode::Drift && handbrake_ > kClutchHoldHandbrake;
    if (brake_in > kReverseLatchBrake)
        reverse_latch_ = true;
    else if (v > kReverseLatchSpeed)
        reverse_latch_ = false;
    float reverse = 0;
    if (v > kForwardSpeed) {
        brake_ = brake_in;
    } else {
        brake_ = 0;
        if (v < kReverseFast || (reverse_latch_ && v < kReverseLatchSpeed)) {
            brake_ = gas;
            gas = 0;
        }
        reverse = brake_in;
    }
    reverse = std::min(reverse + reverse, 1.0f);
    if (gas + kDriveThrottle < reverse) {
        throttle_ = reverse;
        gear_request_ = 0;
    } else {
        throttle_ = clampf(gas, 0, 1);
        // RealDriver::SetLowGear 0x4615b0 über vtable+0x34: zurück auf Automatik (-1) bzw. 1. Gang (2).
        if (gear_request_ == 0) gear_request_ = c.automatic ? -1 : 2;
    }
    // Handschaltung 0x461e70/0x461f40: Anforderung +- 1 über RealDriver+0x1d4, aus R und N nicht hinaus bzw. hinein.
    if (!c.automatic) {
        // Im Drag nach einem Zurücksetzen mindestens der erste Gang (eigene Regel, sonst stünde der Wunsch auf N).
        if (gear_request_ < 0)
            gear_request_ = mode_ == DriveMode::Drag ? std::max(drivetrain_.target, 2) : drivetrain_.target;
        if (c.shift != 0 && gear_request_ != 0)
            gear_request_ = std::clamp(gear_request_ + c.shift, 1, info_.transmission.gear_count + 1);
    } else if (gear_request_ > 0) {
        gear_request_ = -1;
    }
    // Start line (RealDriver::Update 0x4616b4): neutral and brake after the pedal evaluation in every race mode
    // (Race::SetRaceStage 0x434b50 enables it for every driver); SetLowGear 0x4615b0 at green.
    if (start_line_) {
        gear_request_ = 1;
        brake_ = 1;
    } else if (start_released_) {
        gear_request_ = c.automatic ? -1 : 2;
    }
    start_released_ = false;
    driver_clutch(c);

    steering(c, dt);
    nitrous_update(c.nitrous);

    // 0x4774a0: Pedale bereinigen (car+0x3d8 != 1).
    if (throttle_ <= brake_ || throttle_ <= handbrake_) {
        if (throttle_ < kPedalCleanup) throttle_ = 0;
    } else {
        if (brake_ < kPedalCleanup) brake_ = 0;
        if (handbrake_ < kPedalCleanup) handbrake_ = 0;
    }
    engine_.throttle = throttle_;
    // Getriebe: DriveTrain 0x46e5b0 mit der Anforderung des Fahrers (vtable+0x24 / +0x2c).
    if (drivetrain_.foot_clutch)
        foot_gearbox(gear_request_);
    else
        auto_gearbox(gear_request_);

    frame_setup(dt);

    // Teilschritte: n = int(dt / 0.0044) + 1 (0x477d56).
    const int n = static_cast<int>(dt / kSubstepTarget) + 1;
    const float h = dt / static_cast<float>(n);
    for (int i = 0; i < n; ++i) {
        integrate(h);
        if (pre_race_) pre_race_hold();
    }
    refresh_state();
    // 0x426930: car+0x80 = (v - v_vorher) / dt je Bild, gilt im nächsten Bild (0x479290).
    forward_accel_ = dot((body_.vel - vel_prev_) * (1.0f / dt), body_.axis[0]);
    vel_prev_ = body_.vel;
}

// Car::UpdateResetState 0x42a530: car+0x38 0 normal, 1 impact, 2 contact. [car+0x3c]+0x1c counts active collision
// contacts (CollisionBodyWitness 0x467220/0x4672a0); car+0x4cc is the timestamp in seconds.
void Vehicle::update_reset_state() {
    if (reset_state_ == 0) {
        if (collision_contacts_ > 0) reset_state_ = 2;  // 0x42a5a6
        return;
    }
    if (reset_state_ == 1) {
        if (collision_contacts_ != 0 || wheels_on_ground_ != 4) {
            reset_timer_ = 0.0;  // 0x42a59f
            return;
        }
        if (reset_timer_ == 0.0) {
            reset_timer_ = double(time_);  // 0x42a565
            return;
        }
        if (double(time_) - reset_timer_ < kResetGraceTime) return;
    } else {
        if (reset_state_ != 2) return;
        if (collision_contacts_ != 0) return;  // 0x42a53f
        if (wheels_on_ground_ != 4) return;
    }
    reset_state_ = 0;
}

void Vehicle::set_mode(DriveMode mode, int difficulty) {
    mode_ = mode;
    difficulty_ = std::clamp(difficulty, 0, 2);
}

// 0x4774a0 und 0x46cff0 im Drag: Engine+0x84 (Nitro an) und Uhr < Engine+0x88 (Zündzeit) + 0.5 s.
bool Vehicle::drag_nitro_kick() const {
    return mode_ == DriveMode::Drag && nitro_.start != 0 && float(ticks() - nitro_.start) * kNitroTick < kDragNitroKick;
}

// 0x4774a0 vor den Teilschritten: Masse und Vorspannung (0x477100), Körperschalter, Griffwerte je Rad.
void Vehicle::body_switches() {
    // car+0x38: state 0/2 enables body+0x130/+0x134/+0x138 and aero, state 1 disables them. Without wheel contact
    // +0x138 is off. In the race (0x477729, state 4) rest damping +0x130 is off as soon as throttle > 0.3 or all four
    // wheels are on the ground and |forward.z| > 0.15 (CarState+0x38c, +0x58 from the previous frame).
    const bool body_active = reset_state_ != 1;
    body_.rest_damping = body_active;
    body_.damp_spin = body_active;
    body_.use_ground_inertia = body_active && wheels_on_ground_ != 0;
    aero_active_ = body_active;
    if (!pre_race_ &&
        (throttle_ > kRestThrottle || (wheels_on_ground_ == 4 && std::fabs(frame_axis_[0].z) > kRestPitch)))
        body_.rest_damping = false;
}

void Vehicle::frame_setup(float dt) {
    // PhysicsMover::SetMassAndInertia 0x477100: Vorspannung = Gewicht plus Abtrieb, nach Achslast geteilt.
    const float cgx = info_.cg_offset.x;  // 0x6ffde4 = 1
    const float xf = info_.wheels[0].position.x, xr = info_.wheels[2].position.x;
    const float rear_half = ((xf - cgx) / ((xf - cgx) - (xr - cgx))) * 0.5f;
    const float aero = (info_.aero[0] + info_.aero[1]) * std::max(forward_speed_, 0.0f);
    const float weight = aero * info_.aero[2] + kGravity * body_.mass;
    for (size_t i = 0; i < 4; ++i) {
        w_[i].preload = i < 2 ? weight * (0.5f - rear_half) : weight * rear_half;  // Car::UpdatePosition 0x588520
        w_[i].inertia = kWheelInertia;
    }

    body_switches();
    body_.yaw_cap = yaw_torque_cap();  // body+0x1e0

    // Base grip this+0x78 (1.0) times 0.85 (0x6ffdd8), but not in drift (in drag it applies, 0x4774a0) and not without
    // stability control (0x47777b).
    float grip = mode_ == DriveMode::Drift || !stability_control_ ? 1.0f : kBaseGrip;
    const float mph = forward_speed_ * kMph;
    if (handbrake_ < kPedalCleanup)
        handbrake_ramp_ = std::min(kRampUp * dt + handbrake_ramp_, 1.0f);
    else
        handbrake_ramp_ = std::max(handbrake_ramp_ - kRampDown * dt, kRampMin);

    const float slip = forward_speed_ >= kAssistMinSpeed ? slip_angle() : 0.0f;
    const float share = info_.brakes.front_share;  // phys+0x27c
    for (size_t i = 0; i < 4; ++i) {
        Wheel& w = w_[i];
        // Bremse: im Rennen (Zustand 4) 2 * Anteil * Bremse; hinten bei Gas > 0.8, Bremse > 0.5, < 10 mph nur
        // mph * 0.05 (Burnout). Vorn gilt 1 - phys+0x27c, hinten phys+0x27c.
        if (throttle_ <= kBurnoutThrottle || brake_ <= kPedalCleanup || mph >= kBurnoutSpeedMph || i < 2) {
            const float s = i < 2 ? 1.0f - share : share;
            w.brake = (s + s) * brake_;
        } else {
            w.brake = mph * kBurnoutBrake;
        }
        // Handbremse nur hinten (0x6ffe28), über 0.2 plus 0.5.
        w.handbrake = handbrake_with_boost(kHandbrakeRear[i] * handbrake_, slip, mph);
        // Wheel::RearGripAssist 0x4773f0 auf die Hinterräder, über die Schleife aufsummiert (Rad 3 doppelt);
        // nicht im Drift.
        if (i >= 2 && mode_ != DriveMode::Drift) {
            float assist = 1.0f + std::fabs(body_.axis[0].z);
            if (!(w.handbrake > kAssistHandbrake && std::fabs(slip) < kAssistHandbrakeSlip)) {
                const float k = rear_grip_gain();
                assist += std::min(kAssistCap, k * (speed() / kAssistSpeed) * std::fabs(slip));
            }
            grip = ((assist - 1.0f) * handbrake_ramp_ + 1.0f) * grip;
        }
        w.grip_scale = grip;
        if (drag_nitro_kick()) w.grip_scale *= kDragNitroGrip;
    }
    launch_pulse(dt);
}

// Wheel::LaunchPulseAndShiftGrip 0x479640, je Bild am Ende der Radschleife von 0x4774a0. Spalte = Zeile der
// Antriebsart [19 + Leistungsklasse] (0x6f100c).
// 1. DriveTrain+0x68 > 0: alle Räder Griff mal 1 + min(Wert / Spalte, 1). Wer +0x68 schreibt, ist offen
//    (Caliko06 physics.md "U"); hier bleibt es 0.
// 2. Startimpuls (CarState+0x3c8..+0x3d4) für Rennautos (Car+0x24 1..3) mit v vorwärts > 0 und ohne
//    Rücksetz-Schonzeit 0x4280a0 (hier nicht nachgebaut, das Zurücksetzen startet stehend):
//    Ruhe: im Rennen (Zustand 4, hier immer) unter 15 mph je Rad m = min(Schlupf, Last / 3 * Schlupf), das größte
//    m (erstes bei Gleichstand) über 0.5 startet: Faktor = Tabelle 0x705e44(m) / Spalte, Zahl der Takte
//    = ftol((1.5 - Tabelle) * 6 + (Rad & 1)), Takt 0.5 s.
//    Aktiv: Schräglauf über 0.3 rad beendet ihn. Dreht ein Rad mit 2.5 m/s Schlupf durch, läuft der Takt ab und
//    zählt herunter; sonst beendet 1 s ohne Durchdrehen ihn.
//    Solange Takte übrig sind: ungerade Zahl -> Räder 0 und 3, gerade -> Räder 1 und 2 (Datenreihenfolge, also
//    linke bzw. rechte Seite) Griff mal Faktor.
void Vehicle::launch_pulse(float dt) {
    const float column = drivetrain_.row[19 + measure_.car_class];
    if (drivetrain_.launch > 0) {
        const float boost = std::min(drivetrain_.launch * (1.0f / column), 1.0f) + 1.0f;
        for (Wheel& w : w_) w.grip_scale *= boost;
    }
    if (!(forward_speed_ > 0)) return;

    LaunchPulse& p = pulse_;
    if (p.count == 0) {
        if (forward_speed_ * kMph < kPulseMaxMph) {
            int pick = 0;
            float best = 0;
            for (int i = 0; i < 4; ++i) {
                const Wheel& w = w_[size_t(i)];
                const float m = std::min(w.slip, w.load * kPulseLoadShare * w.slip);
                if (m > best) {
                    best = m;
                    pick = i;
                }
            }
            if (best > kPulseMinSlip) {
                const float grip = kPulseGrip(best);
                p.factor = (1.0f / column) * grip;
                p.count = static_cast<int>((kPulseCountBase - grip) * float(kPulseCountScale) + float(pick & 1));
                p.timer = kPulsePeriod;
                p.calm = 0;
            }
        }
    } else {
        const float yaw = forward_speed_ >= kAssistMinSpeed ? slip_angle() : 0.0f;
        if (std::fabs(yaw) <= kPulseMaxYaw) {
            bool spinning = false;
            for (const Wheel& w : w_) spinning = spinning || w.slip >= kPulseSpinSlip;
            if (spinning) {
                p.calm = 0;
                p.timer -= dt;
                if (p.timer < 0) {
                    --p.count;
                    p.timer = kPulsePeriod;
                }
            } else {
                p.calm += dt;
                if (p.calm > kPulseCalmTime) p.count = 0;
            }
        } else {
            p.count = 0;
        }
    }
    if (p.count != 0) {
        const bool odd = p.count % 2 == 1;  // wie im Spiel: negative Zahlen treffen keine der beiden Seiten
        const bool even = p.count % 2 == 0;
        for (int i = 0; i < 4; ++i) {
            Wheel& w = w_[size_t(i)];
            w.grip_scale *= kPulseBaseScale;
            if ((i == 0 || i == 3) ? odd : even) w.grip_scale *= p.factor;
        }
    }
}

// Nitro. Zünden (Taste, 0x431900 -> 0x465490 verfügbar: Rest > 0 und nicht am Brennen; 0x4654f0): Uhr merken und
// einen Schuss vom Rest abziehen. Brennen, solange die Zeit seit dem Zünden den Rest nicht übersteigt (0x4286a0,
// 0x465430); danach Stop 0x465530: Rest = ftol(max(Rest - Zeit, 0) * 4000 + 0.5), Schuss 0. Losgelassene Taste
// stoppt nur mit dem Cheat [0x7000e8]. Aus dem Code gelesen heißt das: ein Druck brennt den ganzen Rest nach Abzug
// eines Schusses (Wirkung im Spiel nicht nachgeprüft).
void Vehicle::nitrous_update(bool press) {
    if (press && nitro_.start == 0 && nitro_.remaining > 0) {
        nitro_.start = (std::max)(ticks(), int64_t(1));
        nitro_.remaining -= nitro_.per_shot;
    }
    if (nitro_.start == 0) return;
    const float elapsed = float(ticks() - nitro_.start) * kNitroTick;
    if (elapsed > float(nitro_.remaining) * kNitroTick) nitrous_stop();
}

void Vehicle::nitrous_stop() {
    const float elapsed = float(ticks() - nitro_.start) * kNitroTick;
    const float left = (std::max)(float(nitro_.remaining) * kNitroTick - elapsed, 0.0f);
    // NOLINTNEXTLINE(bugprone-incorrect-roundings): ftol(x + 0.5) wie im Original, nie negativ
    nitro_.remaining = static_cast<int32_t>(left * 4000.0f + 0.5f);
    nitro_.per_shot = 0;
    nitro_.start = 0;
}

// PhysicsSystem::IntegrateStep 0x46aa40: Ableitungen, Euler, Nachrechnen (0x4772e0), PostStep 0x4783c0.
void Vehicle::integrate(float h) {
    h_ = h;  // 0x6f0738
    // 1. Ableitungen in Listenreihenfolge.
    Vec3 dpos, daxis[3], dp, dl;
    float drest = 0;
    derivative_body(dpos, daxis, dp, dl, drest);
    float dangle[4], domega[4];
    for (size_t i = 0; i < 4; ++i) {
        // Wheel::GetDerivative 0x587170.
        Wheel& w = w_[i];
        dangle[i] = w.omega;
        w.avg_torque = ((w.torque - w.radius * w.fx) + w.avg_torque) * 0.5f;
        float d = (w.avg_torque - kWheelDrag * surface_grip(w.surface).rolling * w.omega) / w.inertia;
        if (w.locked) d = 0;
        if (!w.sliding && h_ > kMinStep) d -= w.slip / (w.radius * h_);
        domega[i] = d;
    }
    // Engine::GetDerivative 0x46cf80.
    const float t_engine = engine_torque_now();
    engine_torque_ = t_engine;
    const float denginge = (t_engine + engine_.reaction) / info_.engine.inertia;
    // DriveTrain::GetDerivative 0x46dfa0 ([+0x60] == 3: 0; [+0x68] und [+0xdc] nur im Drag ungleich 0 bzw. 1).
    float rate = info_.transmission.clutch_rate * (mode_ == DriveMode::Drag ? clutch_factor_ : 1.0f);
    if (drivetrain_.launch > 0)
        rate *= drivetrain_.launch + 1.0f;
    else if (drivetrain_.launch < 0 && drivetrain_.target >= 3)
        rate *= 0.35f;  // 0x6b7204
    const float dclutch = drivetrain_.foot_clutch ? 0.0f : rate * kClutchRate[drivetrain_.state];

    // 2. Euler.
    body_.pos = body_.pos + dpos * h;
    for (int k = 0; k < 3; ++k) body_.axis[k] = body_.axis[k] + daxis[k] * h;
    body_.momentum = body_.momentum + dp * h;
    body_.ang_momentum = body_.ang_momentum + dl * h;
    body_.rest += drest * h;
    for (size_t i = 0; i < 4; ++i) {
        w_[i].angle += dangle[i] * h;
        w_[i].omega += domega[i] * h;
    }
    engine_.omega += denginge * h;
    drivetrain_.clutch += dclutch * h;
    // eOrthonormalizeMatrix 0x40bd40 nach jedem Teilschritt (Reihenfolge vorn, links, oben vermutet).
    body_.axis[0] = normalize(body_.axis[0]);
    body_.axis[1] = normalize(cross(body_.axis[2], body_.axis[0]));
    body_.axis[2] = cross(body_.axis[0], body_.axis[1]);

    // 3. Nachrechnen, Anschlagstöße.
    aux_all();
    bottom_out();
    // 4. Kräfte für den nächsten Teilschritt.
    post_step();
}

// RigidBody::GetDerivative 0x585410. Die Höchstgeschwindigkeitsbremse (+0x1e4 != 0) entfällt: phys+0x290 ist
// bei allen Serienautos 0.
void Vehicle::derivative_body(Vec3& dpos, Vec3 daxis[3], Vec3& dp, Vec3& dl, float& drest) const {
    dpos = body_.vel;
    // RigidBody::SkewTimesMatrix 0x585360: d(Achse)/dt = omega x Achse.
    for (int k = 0; k < 3; ++k) daxis[k] = cross(body_.omega, body_.axis[k]);
    dp = body_.force;
    dl = body_.torque;
    const float spin = length(body_.omega);
    if (body_.damp_spin) dl = dl - body_.ang_momentum * dyn::kSpinDamp(spin);
    const float metric = std::max(length(body_.vel) / kRestSpeed, spin / kRestSpin);
    drest = dyn::kRest(metric) <= body_.rest ? -kRestFall : kRestRise;
    if (body_.rest_damping) {
        dl = dl - body_.ang_momentum * (kRestDampAngular * body_.rest);
        dp = dp - body_.momentum * (kRestDampLinear * body_.rest);
    }
    // Giermoment begrenzen (body+0x1e0 = phys+0x288 = 17).
    if (body_.yaw_cap != 0) {
        if (body_.torque.z > body_.yaw_cap)
            dl.z = body_.yaw_cap;
        else if (body_.torque.z < -body_.yaw_cap)
            dl.z = -body_.yaw_cap;
    }
}

// PhysicsSystem::ComputeAuxiliaries 0x46abd0 in Listenreihenfolge.
void Vehicle::aux_all() {
    aux_body();
    for (Wheel& w : w_) {
        aux_wheel(w);
        aux_suspension(w);
    }
    aux_engine();
    aux_drivetrain();
}

void Vehicle::to_world(Vec3 l, Vec3& out) const {
    out = body_.axis[0] * l.x + body_.axis[1] * l.y + body_.axis[2] * l.z;
}

// omega = R * I^-1 * R^T * L (0x585810), mit der Bodeninversen body+0x190 bei body+0x138.
Vec3 Vehicle::omega_from(Vec3 l) const {
    const float(*inv)[3] = body_.use_ground_inertia ? body_.inv_inertia_ground : body_.inv_inertia;
    const float local[3] = {dot(l, body_.axis[0]), dot(l, body_.axis[1]), dot(l, body_.axis[2])};
    Vec3 out;
    for (int r = 0; r < 3; ++r) {
        const float wl = inv[r][0] * local[0] + inv[r][1] * local[1] + inv[r][2] * local[2];
        out = out + body_.axis[r] * wl;
    }
    return out;
}

// RigidBody::UpdateDerivedState 0x585810.
void Vehicle::aux_body() {
    body_.vel = body_.momentum * body_.inv_mass;
    const float v = length(body_.vel);
    if (v > kMaxSpeed) {
        body_.momentum = body_.momentum * (kMaxSpeed / v);
        body_.vel = body_.momentum * body_.inv_mass;
    }
    body_.omega = omega_from(body_.ang_momentum);
    const float w = length(body_.omega);
    if (w > kMaxSpin) body_.omega = body_.omega * (kMaxSpin / w);
    if (body_.rest < 0) body_.rest = 0;
    body_.force = body_.torque = Vec3{};
    // Schwerkraft am Schwerpunkt (body+0x140 gesetzt).
    add_force_at(body_.force, body_.torque, {0, 0, -kGravity * body_.mass}, {});
}

// Wheel 0x586da0 (Nachrechnen): Kräfte zurücksetzen, Drehwinkel falten, Drehrichtungssperre.
void Vehicle::aux_wheel(Wheel& w) {
    w.fx = w.fy = w.torque = w.slip = 0;
    if (w.angle > kWheelAngleWrap) {
        w.angle -= kWheelAngleWrap;
        if (w.angle > 10 * kWheelAngleWrap) w.angle = 0;
    } else if (w.angle < -kWheelAngleWrap) {
        w.angle += kWheelAngleWrap;
        if (w.angle < -10 * kWheelAngleWrap) w.angle = 0;
    }
    // +0x110: kein Vorzeichenwechsel der Drehzahl innerhalb eines Teilschritts.
    if (w.direction == 0 && w.omega < 0)
        w.omega = 0;
    else if (w.direction == 2 && w.omega > 0)
        w.omega = 0;
    if (w.omega > kSpinEpsilon)
        w.direction = 0;
    else if (w.omega < -kSpinEpsilon)
        w.direction = 2;
    else
        w.direction = 1;
}

// Suspension::Update 0x588580 mit Suspension::FindGround 0x587070 und TwoWheelAckermanSteering 0x588240.
void Vehicle::aux_suspension(Wheel& w) {
    const SuspensionInfo& s = susp_of(w);
    Vec3 attach_world;
    to_world(w.attach, attach_world);
    const Vec3 p = body_.pos + attach_world;
    // Abstand der Fahrbahnebene entlang der Hochachse: t = ((h - p.z) * n.z) / (up . n).
    float t = kNoGround;
    GroundHit hit;
    if (ground_.query(p, hit) && !hit.is_wall) {
        w.normal = hit.normal;
        w.surface = hit.surface;
        // 0x5870e8: the road noise of the surface is added to the ground height.
        const float height = hit.height + surface_noise(hit.surface, p.x, p.y);
        const float c = dot(body_.axis[2], hit.normal);
        if (!(c < kNoGroundCos)) t = ((height - p.z) * hit.normal.z) / c;
    }
    const float raw = t + w.radius;
    const float old = w.x;
    if (raw > s.max_travel) {
        w.x = s.max_travel;
        w.spring_contact = true;
    } else if (raw >= s.min_travel) {
        w.x = raw;
        w.spring_contact = true;
    } else {
        w.x = s.min_travel;
        w.spring_contact = false;
    }
    if (h_ > kRateMinStep) w.x_rate = (w.x - old) / h_;

    // Radachsen: Lenkmatrix (Ackermann), dann Radmitte = Anlenkpunkt + (0, 0, x).
    float steer = 0;
    if (w.steer_index >= 0) {
        // 0x588240: Lenkwinkel a aus dem Lenk-short, kurveninneres Rad a, äußeres L*a / (a*T + L).
        const int16_t raw_short = static_cast<int16_t>(static_cast<int>(steering_.degrees() * 65536.0f) / 360);
        float a = static_cast<float>(static_cast<uint16_t>(raw_short)) * (kTwoPi / 65536.0f);
        if (a > kPi) a -= kTwoPi;
        const bool positive = a >= 0;
        const float aa = std::fabs(a);
        const float wheelbase = info_.wheels[0].position.x - info_.wheels[2].position.x;
        const float track = info_.wheels[0].position.y - info_.wheels[1].position.y;
        const float outer = wheelbase * aa / (aa * track + wheelbase);
        const float m0 = positive ? aa : -outer;
        const float m1 = positive ? outer : -aa;
        steer = w.steer_index == 0 ? m0 : m1;
    }
    const float cs = sim::cos(steer), sn = sim::sin(steer);
    w.local_axis[0] = {cs, sn, 0};
    w.local_axis[1] = {-sn, cs, 0};
    w.local_axis[2] = {0, 0, 1};
    for (int k = 0; k < 3; ++k) to_world(w.local_axis[k], w.world_axis[k]);
    const Vec3 hub_local = w.attach + Vec3{0, 0, w.x};
    Vec3 r;
    to_world(hub_local, r);
    w.hub = body_.pos + r;
    w.hub_velocity = body_.vel + cross(body_.omega, r);

    // Federkraft: (max(x,0)*k0 + 1)*k1*x + Dämpfer + Vorspannung + Stabilisator, nie negativ.
    if (w.spring_contact) {
        float f = (std::max(w.x, 0.0f) * s.progressive + 1.0f) * s.spring * w.x +
                  (w.x_rate > 0 ? s.bump : s.rebound) * w.x_rate + w.preload;
        f += (w.x - w_[static_cast<size_t>(w.partner)].x) * s.anti_roll;  // + [0x734538] * Überhub, im Abbild 0
        w.spring_force = f < 0 ? 0 : f;
    } else {
        w.spring_force = 0;
    }
}

// Engine 0x46ca90: Drehzahl in [idle, max] halten, Begrenzer setzen und lösen.
void Vehicle::aux_engine() {
    const EngineInfo& e = info_.engine;
    engine_.omega = clampf(engine_.omega, e.idle_rpm * kRpmToRadPerSec, e.max_rpm * kRpmToRadPerSec);
    engine_.reaction = 0;
    const float rpm = engine_.omega * kRadPerSecToRpm;
    if (engine_.limiter_until == 0) {
        if (e.max_rpm - kLimiterMargin < rpm)
            engine_.limiter_until = time_ + dyn::kLimiterCut[std::clamp(drivetrain_.gear, 0, 7)];
    } else if (engine_.limiter_until < time_) {
        engine_.limiter_until = 0;
    }
    if (mode_ == DriveMode::Drag)
        drag::update_heat(heat_, time_, rpm, e.redline_rpm,
                          start_line_ || (drivetrain_.gear == 2 && drivetrain_.launch > 0));
}

// Engine::ComputeTorque 0x46cff0 (ohne Nitro, ohne Drag-Start).
float Vehicle::engine_torque_now() const {
    const EngineInfo& e = info_.engine;
    const float rpm = engine_.omega * kRadPerSecToRpm;
    const dyn::UniformTable curve{9, e.idle_rpm, e.max_rpm, torque_curve_.data()};
    const dyn::UniformTable brake{3, e.idle_rpm, e.max_rpm, e.engine_brake.data()};
    const float thr = engine_.limiter_until == 0 ? engine_.throttle_scale * engine_.throttle : 0.0f;
    float drive = curve(rpm) * power_scale_ * boost_power_;  // Engine+0xa0 = car+0x404
    if (info_.torque_boost) drive *= kTorqueBoost;           // Engine+0x74 (0x46d014)
    drive *= thr;
    if (nitro_.start != 0) {
        // Engine+0x84: Nitrotabelle Engine+0x60 (Leerlauf bis Schaltdrehzahl) mal phys+0x2ac, unabhängig vom Gas.
        const dyn::UniformTable nitro{9, e.idle_rpm, e.redline_rpm, dyn::kNitroTorqueData};
        drive += nitro(rpm) * info_.nitrous_strength;
        if (drag_nitro_kick()) drive *= kDragNitroTorque;
    }
    drive *= drag::heat_torque_scale(heat_.heat);  // außerhalb des Drags bleibt die Hitze 0
    float drag = -((1.0f - thr) * brake(rpm));
    if (engine_.limiter_until > 0 && drivetrain_.gear != 1) drag *= kLimiterBrake;
    float t = drag + drive;
    if (t < 0) {
        if (drivetrain_.gear == 1)
            t *= kNeutralBrake;
        else if (!stability_control_)
            t *= kFreeEngineBrake;  // 0x46d19f
    }
    return t;
}

// DriveTrain 0x46d680: Wellendrehzahl aus den angetriebenen Rädern.
float Vehicle::shaft_speed() const {
    const TransmissionInfo& t = info_.transmission;
    float s = 0;
    if (t.rear_drive_split >= kSplitMin) s = (w_[3].omega + w_[2].omega) * 0.5f * t.final_drive_rear;
    if (t.rear_drive_split < kSplitMax) {
        s = (w_[1].omega + w_[0].omega) * 0.5f * t.final_drive_front + s;
        if (t.rear_drive_split >= kSplitMin) s *= 0.5f;
    }
    return s * t.ratios[static_cast<size_t>(drivetrain_.gear)];
}

// DriveTrain::GetDifferentialAngularAcceleration 0x46d9f0.
float Vehicle::shaft_accel() const {
    const TransmissionInfo& t = info_.transmission;
    auto acc = [](const Wheel& w) { return (w.torque - w.radius * w.fx) / w.inertia; };
    float s = 0;
    if (t.rear_drive_split >= kSplitMin) s = (acc(w_[2]) + acc(w_[3])) * 0.5f * t.final_drive_rear;
    if (t.rear_drive_split < kSplitMax) {
        s = (acc(w_[0]) + acc(w_[1])) * 0.5f * t.final_drive_front + s;
        if (t.rear_drive_split >= kSplitMin) s *= 0.5f;
    }
    return s * t.ratios[static_cast<size_t>(drivetrain_.gear)];
}

// DriveTrain::GetDifferentialAngularVelocity 0x46d830: mittlerer Längsschlupf der angetriebenen Räder.
float Vehicle::driven_slip() const {
    const float split = info_.transmission.rear_drive_split;
    float s = 0;
    int n = 0;
    if (split >= kSplitMin) s = w_[3].slip_hold + w_[2].slip_hold, n = 2;
    if (split < kSplitMax) s = w_[1].slip_hold + w_[0].slip_hold + s, n += 2;
    return n ? s / static_cast<float>(n) : 0.0f;
}

// DriveTrain::Idling 0x46e540.
bool Vehicle::idling() const {
    return engine_.throttle < kIdleThrottle &&
           drivetrain_.shaft_omega <= info_.engine.idle_rpm * kRpmToRadPerSec + kRateMinStep;
}

// DriveTrain 0x46d8b0: angetriebene Räder auf die Motordrehzahl setzen.
void Vehicle::sync_wheels_to_engine(float engine_omega) {
    const TransmissionInfo& t = info_.transmission;
    const float base = shaft_speed();
    const bool slow = speed() * kMph < kSyncAverageMph;
    const float ratio = t.ratios[static_cast<size_t>(drivetrain_.gear)];
    auto axle = [&](Wheel& a, Wheel& b, float fd) {
        const bool avg = slow || (!a.in_contact && !b.in_contact);
        const float d = (engine_omega - base) / (ratio * fd);
        if (avg) {
            const float m = (a.omega + b.omega) * 0.5f;
            a.omega = m + d;
            b.omega = m + d;
        } else {
            a.omega += d;
            b.omega += d;
        }
    };
    if (t.rear_drive_split >= kSplitMin) axle(w_[2], w_[3], t.final_drive_rear);
    if (t.rear_drive_split < kSplitMax) axle(w_[0], w_[1], t.final_drive_front);
}

// DriveTrain::Update 0x46db60, closed clutch in gear: engine and driven wheels turn together.
void Vehicle::sync_engine_and_wheels() {
    DriveTrain& d = drivetrain_;
    const float diff = d.shaft_omega - engine_.omega;
    if (engine_.throttle > kDriveThrottle && driven_slip() > 0) {
        d.shaft_omega = engine_.omega;
        sync_wheels_to_engine(engine_.omega);
    } else if (diff > 0) {
        engine_.omega += diff * kEnginePull;  // [0x6fff2c] = 1: nur nach oben ziehen
    }
}

// DriveTrain::Update 0x46db60 (branch [+0x60] != 3; the driver's own clutch is aux_foot_drivetrain).
void Vehicle::aux_drivetrain() {
    DriveTrain& d = drivetrain_;
    d.shaft_omega = shaft_speed();
    if (d.foot_clutch) {
        aux_foot_drivetrain();
        return;
    }
    switch (d.state) {
        case 3:
            d.idle_brake = d.row[24];
            engine_.throttle_scale = 1;
            // 0x46dc98: die Uhr des Schubs beginnt beim ersten Schritt mit guter Güte und geschlossener Kupplung, also
            // schon beim Schaltwunsch, nicht erst beim Einkuppeln.
            if (mode_ == DriveMode::Drag && d.launch > 0 && boost_start_ == 0) boost_start_ = time_;
            if (d.gear != 1) {
                sync_engine_and_wheels();
                if (idling()) d.state = 0;
            }
            if (d.gear != d.target) {
                d.pending = 1;
                d.state = 0;
                if (d.gear == 1 && d.target == 2) d.idle_brake = d.row[26];
            }
            if (d.hold_open) d.state = 1;  // 0x46ddb4
            break;
        case 2:
            engine_.throttle_scale = d.hold_open ? 1.0f : kEngagedScale;  // 0x46ddc5
            if (d.clutch >= 1) {
                d.clutch = 1;
                if (std::fabs(engine_.omega - d.shaft_omega) <= kLockRange || d.gear == 1) d.state = 3;  // 0x46e580
            }
            if (idling() && d.gear != 1) d.state = 0;
            if (d.hold_open) d.state = 1;  // 0x46de27
            break;
        case 0:
            engine_.throttle_scale = d.hold_open ? 1.0f : 0.0f;  // 0x46de38
            if (d.clutch <= 0) {
                d.clutch = 0;
                d.state = 1;
            }
            if (d.hold_open) d.state = 1;  // 0x46de6f
            break;
        default:                                                 // 1
            engine_.throttle_scale = d.hold_open ? 1.0f : 0.0f;  // 0x46de79
            d.gear = d.target;
            if (d.pending != 0 || !idling()) {
                d.pending = 0;
                if (!d.hold_open) d.state = 2;  // 0x46dead
                random_offsets();
            }
            break;
    }
    shift_boost();
}

// 0x46df05: Schub nach dem Einkuppeln; nach 0.5 s enden Schub und Güte.
void Vehicle::shift_boost() {
    DriveTrain& d = drivetrain_;
    if (mode_ == DriveMode::Drag && d.state == 3 && boost_start_ > 0) {
        const float t = time_ - boost_start_;
        const float scale = drag::boost_scale(d.launch, t);
        if (scale > 1.0f) engine_.throttle_scale = scale;
        if (t >= drag::kBoostSeconds) boost_start_ = 0, d.launch = 0;
    }
}

// PhysicsMover 0x477300 mit Suspension 0x588ab0: Stoß, wenn ein Federbein am oberen Anschlag in den Boden fährt;
// danach alles mit Schritt 0 nachrechnen. Vermutet: 0x47ac00 liefert im Rennen 0.
void Vehicle::bottom_out() {
    bool any = false;
    for (Wheel& w : w_) {
        if (w.x != susp_of(w).max_travel) continue;
        Vec3 r;
        to_world(w.attach + Vec3{0, 0, w.x}, r);
        const Vec3 vp = body_.vel + cross(body_.omega, r);
        const float into = -dot(w.normal, vp);
        if (into < 0) continue;
        const float j = kBottomOut * into * body_.mass;
        bottom_out_total_ += j;
        // RigidBody 0x584e30: Impuls und Drehimpuls, je auf 1000 bzw. 10 begrenzt.
        Vec3 imp = w.normal * j;
        const float il = length(imp);
        if (il > kImpulseClamp) imp = imp * (kImpulseClamp / il);
        body_.momentum = body_.momentum + imp;
        Vec3 ang = cross(r, imp);
        const float al = length(ang);
        if (al > kAngularImpulseClamp) ang = ang * (kAngularImpulseClamp / al);
        body_.ang_momentum = body_.ang_momentum + ang;
        any = true;
    }
    if (any) {
        const float h = h_;
        h_ = 0;
        aux_all();
        h_ = h;
    }
}

// Aerodynamics 0x462f90, first call of PostStep 0x4783c0. Drag k * v * |v| against the velocity, doubled when coasting
// and then 0.1 m below the centre of gravity. Downforce grows linearly with speed, is scaled by cos^4 between velocity
// and nose and acts one metre in front of and behind the centre of gravity, so it holds the pitch angle. In the air the
// original splits the sum 0.4 / 0.41 and scales it with up.z. The slipstream (car+0x47c) only takes away drag.
void Vehicle::aero_forces() {
    if (!aero_active_) return;                         // PhysicsMover+0x50+0x30 = car+0x38 == 0 or 2
    const float s = length(body_.vel) / power_scale_;  // aero+8 = car+0x404
    const float coast = 1.0f - throttle_;              // aero+0x10
    const bool grounded = float(wheels_on_ground_) * 0.25f >= kAeroGrounded;
    const float k = -(info_.drag * (1.0f - slipstream_) * s * (coast * (kCoastDrag - 1.0f) + 1.0f));
    add_force_at(body_.force, body_.torque, body_.vel * k, {0, 0, grounded ? coast * kCoastArm : 0.0f});

    const Vec3 dir = s > kAeroMinSpeed ? body_.vel * (1.0f / s) : Vec3{1, 0, 0};
    const float c = std::max(dot(dir, body_.axis[0]), 0.0f);
    const float lift = c * c * c * c * (grounded ? 1.0f : std::max(body_.axis[2].z, 0.0f)) * s;
    float front = info_.aero[0], rear = info_.aero[1];
    if (wheels_on_ground_ == 0) {
        const float sum = front + rear;
        front = sum * kAirFrontShare;
        rear = sum * kAirRearShare;
    }
    add_force_at(body_.force, body_.torque, body_.axis[2] * (-front * lift), body_.axis[0]);         // 0x705f00
    add_force_at(body_.force, body_.torque, body_.axis[2] * (-rear * lift), body_.axis[0] * -1.0f);  // 0x705f10
}

// PhysicsMover::PostStep 0x4783c0 (ohne die dritte Art 0x479510).
void Vehicle::post_step() {
    aero_forces();
    // Wheel::SetContactAndLoad 0x586f10: Aufstandspunkt und Last aus der Federkraft.
    for (Wheel& w : w_) {
        w.in_contact = w.spring_contact;
        if (w.in_contact) w.contact = w.hub - w.normal * w.radius;
        if (w.spring_force > 0) {
            const Vec3 lat = w.world_axis[1];
            const Vec3 c = cross(lat, w.normal);
            const float a = std::max(dot(cross(c, lat), w.normal) * kAlignGain - kAlignOffset, kAlignMin);
            w.load = a * w.spring_force;
        } else {
            w.load = 0;
        }
    }
    solve_contacts();
    for (Wheel& w : w_) {
        if (!w.spring_contact) continue;
        // Über-Auto (set_boost): Hebelarm nach unten durch den Griff-Faktor, sonst wirft der zusätzliche Griff das Auto
        // auf zwei Räder (#3991). Ohne Schalter (Faktor 1) ändert sich nichts.
        Vec3 arm = w.contact - body_.pos;
        arm = arm - body_.axis[2] * (dot(arm, body_.axis[2]) * (1.0f - 1.0f / boost_grip_));
        add_force_at(body_.force, body_.torque, w.world_force, arm);
    }
    front_drive_assist();
    // Car::UpdateSpeed 0x4791f0: spin damping while fewer than two wheels touch the ground (not in reset state
    // car+0x38 == 1/2).
    if (reset_state_ != 1 && reset_state_ != 2 && wheels_on_ground_ < 2) {
        const float k = -dyn::kAirSpin(length(body_.omega)) * body_.mass;
        body_.torque = body_.torque + body_.omega * k;
    }
    steer_assist();
    if (boost_grip_ > 1) level_boosted();
    if (mode_ == DriveMode::Drag && wheels_on_ground_ >= 4) drag_pitch();
    if (mode_ == DriveMode::Drift) drift_yaw_damping();
}

// 0x479c30 (physics/assists.h): not in drift, front wheel force along the car as in 0x587de0.
void Vehicle::front_drive_assist() {
    if (mode_ == DriveMode::Drift) return;
    FrontDriveFrame f;
    f.axis = {frame_axis_[0], frame_axis_[1], frame_axis_[2]};
    f.velocity = frame_velocity_;
    for (size_t i = 0; i < 2; ++i)
        f.front_long[i] = w_[i].fx * w_[i].local_axis[0].x + w_[i].local_axis[1].x * w_[i].fy;
    f.cg_height = info_.cg_offset.z;
    f.rear_drive_split = info_.transmission.rear_drive_split;
    f.wheels_on_ground = wheels_on_ground_;
    body_.torque = body_.torque + front_drive_torque(f);
}

// 0x42a860 (physics/assists.h), axes and speed as at the start of the frame. In every mode, drift included: the
// original asks for car+0x1c, the race record every player and opponent gets when a race is set up (0x434a80).
void Vehicle::steer_assist() {
    SteerAssistFrame f;
    f.omega = body_.omega;
    f.axis = {frame_axis_[0], frame_axis_[1], frame_axis_[2]};
    f.velocity = frame_velocity_;
    f.mass = body_.mass;
    f.steer = steering_.degrees() * kDegToRad;
    f.wheels_on_ground = wheels_on_ground_;
    body_.torque = body_.torque + steer_assist_torque(f);
}

// Über-Auto (set_boost), nicht aus Speed.exe: aufrichten (#3994). Im Spiel dreht ein Auto nach Wandstoß oder Kante in
// der Luft einfach weiter (0x4791f0 dämpft erst ab 0,4 rad/s, etwas Aufrichtendes gibt es nicht); mit dem Tempo des
// Über-Autos lag es dann auf der Seite oder ging mit der Nase voran in den Boden. In der Luft werden Rollen und
// Nicken zur Waagrechten geregelt, am Boden nur das Rollen über 15 Grad (Fahrt auf zwei Rädern an einer Wand) und,
// solange nicht alle vier Räder stehen, das Nicken über 15 Grad: Nach einer harten Landung auf der Hinterachse liegen
// die Vorderräder fast ohne Last noch auf, das Auto zählt nicht als in der Luft und kippte bis 50 Grad auf die Nase.
void Vehicle::level_boosted() {
    const Vec3 forward = body_.axis[0], left = body_.axis[1], up = body_.axis[2];
    const bool airborne = wheels_on_ground_ < 2;
    const float roll = sim::atan2(left.z, up.z);
    const float free = airborne ? 0.0f : kLevelFreeRoll;
    const float excess = roll - std::clamp(roll, -free, free);
    const float ixx = info_.inertia_matrix[0], iyy = info_.inertia_matrix[5];
    if (airborne || excess != 0)
        body_.torque =
            body_.torque + forward * (ixx * (-kLevelStiffness * excess - kLevelDamping * dot(body_.omega, forward)));
    const float pitch = sim::asin(std::clamp(forward.z, -1.0f, 1.0f));
    const float over = pitch - std::clamp(pitch, -free, free);
    if (airborne || (wheels_on_ground_ < 4 && over != 0))
        body_.torque = body_.torque + left * (iyy * (kLevelStiffness * over - kLevelDamping * dot(body_.omega, left)));
}

// 0x479290 im Drag, wenn Car+0x3cc >= 4 (alle vier Räder am Boden, derselbe Zähler wie in 0x4791f0), Car+0x38 == 0 und
// |Schräglauf| < 5 Grad: Moment -k um die Linksachse (car+0xa0) mit k = Vorwärtsbeschleunigung * 1.5, begrenzt auf
// -3..4 (mit Nitro 7). Hebt beim Beschleunigen die Front. Schräglauf und Achse aus CarState/Car, also Stand am
// Bildanfang.
void Vehicle::drag_pitch() {
    if (!(std::fabs(frame_slip_ * kRadToDeg) < kDragPitchSlipDeg)) return;
    float k = forward_accel_ * kDragPitchGain;
    const float hi = nitro_.start != 0 ? kDragPitchMaxNitro : kDragPitchMax;
    if (k > hi)
        k = hi;
    else if (k < kDragPitchMin)
        k = kDragPitchMin;
    body_.torque = body_.torque - frame_axis_[1] * k;
}

// DriftMode::YawDamping 0x479350 (Drift, Spieler und KI). Dämpft nur Gieren, das den Schräglauf vergrößert
// (Schräglauf * Gierrate > 0): Moment um die Hochachse car+0xb0 = Zeile[Schwierigkeit] * g(|Schräglauf|) *
// Gierrate, Zeile nach Antriebsart (-14/-11/-7 Front, -9/-7.5/-5 Allrad, -10/-9/-8 Heck). Dazu Gleitfaktor der
// Hinterräder aus Zeile[3] * |Gierrate| + (1 - Zeile[3]) * |Schräglauf|.
void Vehicle::drift_yaw_damping() {
    const float* row = drivetrain_.row;
    const float slip = frame_slip_, yaw = frame_yaw_;
    if (slip * yaw > 0) {
        const float k = row[difficulty_] * dyn::kDriftYaw(std::fabs(slip)) * yaw;
        body_.torque = body_.torque + frame_axis_[2] * k;
    }
    const float s = dyn::kDriftSlide(std::fabs(yaw) * row[3] + (1.0f - row[3]) * std::fabs(slip));
    w_[2].slide_scale = w_[3].slide_scale = s;
}

// DriveTrain::ApplyClutchTorque 0x46e020: Moment über Getriebe und Achsdifferenziale auf die Räder.
void Vehicle::apply_clutch_torque(float torque) {
    DriveTrain& d = drivetrain_;
    if (d.gear == 1) return;
    d.clutch_torque += torque;
    engine_.reaction -= torque;
    const TransmissionInfo& t = info_.transmission;
    const float out = torque * t.ratios[static_cast<size_t>(d.gear)];
    const float front = (1.0f - t.rear_drive_split) * t.final_drive_front * out;
    const float rear = out * t.final_drive_rear * t.rear_drive_split;
    auto share_of = [this](const Wheel& a, const Wheel& b) {
        return axle_share(a.omega, b.omega, a.in_contact && b.in_contact, pulse_.count);
    };
    const float sf = share_of(w_[0], w_[1]);
    if (!w_[0].locked) w_[0].torque += (1.0f - sf) * front;
    if (!w_[1].locked) w_[1].torque += sf * front;
    // Hinten: Anteil von Rad 2 = omega2 / (omega2 + omega3).
    const float sr = share_of(w_[3], w_[2]);
    if (!w_[2].locked) w_[2].torque += sr * rear;
    if (!w_[3].locked) w_[3].torque += (1.0f - sr) * rear;
}

// DriveTrain 0x46e270: Kupplungsmoment zu Beginn der Reifenrechnung.
void Vehicle::clutch_torques() {
    DriveTrain& d = drivetrain_;
    d.clutch_torque = 0;
    if (d.state == 0 || d.state == 2) {
        const float delta = clampf(engine_.omega - d.shaft_omega, -kClutchSlipClamp, kClutchSlipClamp);
        float k = info_.transmission.clutch_stiffness;
        const float slip_rpm = (d.shaft_omega - engine_.omega) * kRadPerSecToRpm;
        if (d.last_slip_rpm != 0 && slip_rpm * d.last_slip_rpm < 0 && std::fabs(slip_rpm) > kClutchFlipRpm &&
            std::fabs(d.last_slip_rpm) > kClutchFlipRpm)
            k *= kClutchFlip;
        d.last_slip_rpm = slip_rpm;
        apply_clutch_torque(k * d.clutch * delta);
    } else if (d.state == 3) {
        apply_clutch_torque(engine_torque_now());
    }
}

// DriveTrain 0x46e360: bei geschlossener Kupplung Motor und Welle gleich beschleunigen.
void Vehicle::clutch_iteration() {
    DriveTrain& d = drivetrain_;
    if (d.state != 3) return;
    const TransmissionInfo& t = info_.transmission;
    const float ie = info_.engine.inertia;
    const float engine_acc = (engine_torque_now() + engine_.reaction) / ie;
    const float shaft_acc = shaft_accel();
    const float ratio = t.ratios[static_cast<size_t>(d.gear)];
    float inv = 1.0f / ie;
    if (t.rear_drive_split < kSplitMax) {
        const float k = ratio * t.final_drive_front;
        inv = ((1.0f - t.rear_drive_split) / w_[0].inertia) * k * k * 0.5f + inv;
    }
    if (t.rear_drive_split >= kSplitMin) {
        const float k = ratio * t.final_drive_rear;
        inv = (k / w_[2].inertia) * k * t.rear_drive_split * 0.5f + inv;
    }
    apply_clutch_torque((engine_acc - shaft_acc) / inv);
}

// DriveTrain 0x46e440 ([0x6fff2c] = 1): Schub und Motorbremse begrenzen.
void Vehicle::engine_drag_limit() {
    DriveTrain& d = drivetrain_;
    if (d.gear != 1 && d.state == 3) {
        const float lag = d.shaft_omega - engine_.omega;
        if ((engine_.throttle <= kDriveThrottle || driven_slip() <= 0) && lag < 0) {
            const float t2 = std::fabs(engine_torque_now() * 2.0f);
            engine_.reaction += clampf(lag * info_.transmission.clutch_stiffness, -t2, t2);
        }
    }
    const float t = engine_torque_now();
    const float sum = engine_.reaction + t;
    if (engine_.reaction < t && sum < 0) engine_.reaction += dyn::kIdleBrake(sum) * d.idle_brake * sum;
}

// PhysicsMover::SolveWheelContacts 0x478570.
void Vehicle::solve_contacts() {
    clutch_torques();
    for (Wheel& w : w_) tire_forces(w);
    const Vec3 fb = {dot(body_.force, body_.axis[0]), dot(body_.force, body_.axis[1]), 0};
    const float inv_izz = body_.inv_inertia[2][2];  // body+0x178
    for (int iter = 0; iter < 5; ++iter) {
        float fx[4], fy[4];
        float sx = fb.x, sy = fb.y, yaw = 0;
        for (size_t i = 0; i < 4; ++i) {
            const Wheel& w = w_[i];
            fx[i] = w.fx * w.local_axis[0].x + w.local_axis[1].x * w.fy;
            fy[i] = w.local_axis[1].y * w.fy + w.local_axis[0].y * w.fx;
            sx += fx[i];
            sy += fy[i];
            yaw += fy[i] * w.attach.x - fx[i] * w.attach.y;
        }
        const float ax = sx * body_.inv_mass, ay = sy * body_.inv_mass;
        yaw *= inv_izz;
        // Je haftendes Rad: Längskraft so nachführen, dass Raddrehung und Bodenbewegung zusammenpassen.
        for (Wheel& w : w_) {
            if (w.sliding || w.locked) continue;
            const float a_long = contact_long_accel(ax, ay, yaw, w.attach, w.local_axis[0], w.local_axis[1]);
            w.fx = ((((w.torque - w.radius * w.fx) / w.inertia) * w.radius - a_long) / w.radius) * w.inertia + w.fx;
        }
        clutch_iteration();
    }
    for (Wheel& w : w_) tire_clamp(w);
    engine_drag_limit();
}

// Wheel::LockTest 0x587220.
void Vehicle::lock_test(Wheel& w, float limit) {
    const float b = (info_.brakes.brake_torque * w.brake * kBrakeFactor +
                     info_.brakes.handbrake_torque * w.handbrake * kHandbrakeFactor) *
                    kLockFactor;
    if (b <= w.radius * limit + std::fabs(w.omega) * kLockSpin) {
        w.locked = 0;
    } else if (b > 1.0f) {
        w.locked = 1;
        w.omega = 0;
    } else {
        w.locked = 0;
        w.omega = 0;
    }
}

// Wheel::LateralForceCurve 0x587740 (Zweig [0x6f0868] = 1).
float Vehicle::lateral_curve(const Wheel& w, float load, float slip_abs) const {
    const TireInfo& t = tire_of(w);
    const float idx = ((slip_abs * kRadToDeg) / t.peak_slip_deg) * 12.0f * 0.5f;  // 0x6ccbb4 = 12
    const int i = static_cast<int>(idx);
    const float x = (kLateralLoad * load) / t.load_scale;
    if (i > 5) return dyn::kLateral[6](x) * t.lateral_scale * kLateralGain;
    const float a = dyn::kLateral[i](x);
    const float b = dyn::kLateral[i + 1](x);
    return ((b - a) * (idx - static_cast<float>(i)) + a) * t.lateral_scale * kLateralGain;
}

// Wheel::ForceKineticAndLateral 0x587330.
void Vehicle::tire_forces(Wheel& w) {
    const BrakeInfo& br = info_.brakes;
    const float bt = br.brake_torque * w.brake * kBrakeFactor;
    const float ht = br.handbrake_torque * w.handbrake * kHandbrakeFactor;
    if (!w.locked) w.torque += w.omega > 0 ? -bt : bt;
    if (!w.locked) w.torque += w.omega > 0 ? -ht : ht;
    const float vx = dot(w.hub_velocity, w.world_axis[0]);
    const float vy = dot(w.hub_velocity, w.world_axis[1]);
    const float alpha = folded_slip_angle(vx, vy);
    w.slip_angle = alpha;
    w.slip = w.radius * w.omega - vx;
    w.slip_hold = w.slip;
    // Bremsmoment bei rückwärts schlupfendem Rad ohne Handbremse auf 15 % (Schalter car+0x3c->+0x1c vermutet 0).
    if (w.slip < -kSlideSpeed && w.torque < 0 && ht == 0) w.torque *= kAntiLock;
    const float s = std::sqrt(w.slip * w.slip + vy * vy);
    if (s != 0 && (vy != 0 || vx != 0)) {
        float mu = surface_grip(w.surface).slide * tire_of(w).sliding_friction * w.slide_scale * w.grip_scale *
                   power_scale_ * boost_grip_;             // +0x17c
        if (!stability_control_) mu *= free_rear_grip(w);  // 0x58754f
        const float k = (1.0f / s) * mu * w.load;
        lock_test(w, std::fabs(vx) * (1.0f / std::sqrt(vx * vx + vy * vy)) * mu * w.load);
        if (kSlideSpeed < std::fabs(w.slip) || tire_of(w).peak_slip_deg < std::fabs(alpha) || w.locked) {
            // Gleiten: Kraft entlang des Schlupfvektors mit der Gleitgrenze. tire[+0] (Grad) gegen alpha (rad)
            // wie im Original, greift also praktisch nie.
            w.sliding = true;
            w.fx = w.slip * k;
            w.fy = -(k * vy);
            if (forward_speed_ * kMph < 1.0f && mu > 0.1f) {
                mu = 1.0f / mu;
                w.fx *= mu;
                w.fy *= mu;
            }
            return;
        }
    }
    w.sliding = false;
    w.fx = w.torque / w.radius;
    const float sv = vx <= 0 ? -1.0f : 1.0f;
    const float sa = alpha <= 0 ? 1.0f : -1.0f;
    w.fy = lateral_curve(w, w.load, std::fabs(alpha)) * sa * sv * boost_grip_;
}

// Wheel::ForceClampAndWorld 0x587830.
void Vehicle::tire_clamp(Wheel& w) {
    bool boost = false;
    if (w.torque > 0 && !w.locked) {
        boost = true;
        w.fx *= kDriveBoost;
    }
    const float f = std::sqrt(w.fx * w.fx + w.fy * w.fy);
    float limit = surface_grip(w.surface).grip * tire_of(w).static_friction * w.slide_scale * w.grip_scale *
                  power_scale_ * w.load * boost_grip_;
    if (!stability_control_) limit *= free_rear_grip(w);  // 0x5878ae
    if (f <= limit || f <= kMinStep) {
        if (boost) w.fx /= kDriveBoost;
    } else {
        w.fx *= limit / f;
        w.fy *= limit / f;
    }
    w.grip_use = (limit <= kMinStep || f / limit > 1.0f) ? 1.0f : f / limit;
    if (w.sliding || w.locked) w.grip_use = 1;
    if (!w.in_contact) w.grip_use = 0;
    // Ein Teil der Seitenkraft schiebt nach vorn: Fx -= 0.5 * sin(alpha) * Fy, sobald |v_längs| > 1.
    const float vx = dot(w.hub_velocity, w.world_axis[0]);
    const float vy = dot(w.hub_velocity, w.world_axis[1]);
    const float alpha = folded_slip_angle(vx, vy);
    if (std::fabs(vx) > 1.0f) w.fx -= sim::sin(alpha) * w.fy * kSlideDrag;
    w.world_force = w.world_axis[0] * w.fx + w.world_axis[1] * w.fy + w.world_axis[2] * w.load;
}

// DriveTrain 0x46e5b0: Automatik (-1) oder Gangwunsch (0 = R, 2.. = Gang).
void Vehicle::auto_gearbox(int request) {
    DriveTrain& d = drivetrain_;
    const TransmissionInfo& t = info_.transmission;
    const EngineInfo& e = info_.engine;
    if (request != -1) {
        if (request == d.gear || request == d.target) return;
        d.target = request;
        rate_shift(rpm());  // 0x46e925: bei jedem Hochschalten, auch N -> 1
        return;
    }
    const int g = d.gear;
    const float rpm = engine_.omega * kRadPerSecToRpm;
    if (g < 2) {
        d.target = 2;
        if (d.state == 3) rate_shift(rpm);  // 0x46e72c
        return;
    }
    if (d.state != 3) return;
    // 0x46d700 mit cl = 0: Versatz +0x78 (zufällig). Grenze im Drag der Begrenzer statt der Redline.
    const float limit = mode_ == DriveMode::Drag ? e.max_rpm : e.redline_rpm;
    const float up_here = std::min(d.up_offset + d.up_rpm[static_cast<size_t>(g)], limit);
    float down = d.down_offset + d.down_rpm[static_cast<size_t>(g)];
    float floor_rpm = 0;
    if (g == 2) {
        down = engine_.throttle >= kDriveThrottle ? 0.0f : e.idle_rpm + kShiftFallback;
    } else {
        floor_rpm = downshift_floor_rpm(g - 1);
    }
    if (rpm < up_here || t.gear_count + 1 <= g) {
        if (rpm <= down && rpm <= floor_rpm) d.target = g - 1;
    } else {
        bool all = true;
        for (const Wheel& w : w_) all = all && w.in_contact && w.slip < kUpShiftSlip;
        if (all) {
            d.target = g + 1;
            rate_shift(rpm);
        }
    }
}

// Steering (physics/steering.h) with the driver's inputs.
void Vehicle::steering(const VehicleControls& c, float dt) {
    SteeringFrame f;
    f.input = c.steer;
    f.forward_speed = forward_speed_;
    f.speed = speed();
    f.slip_angle = forward_speed_ >= kAssistMinSpeed ? slip_angle() : 0.0f;
    f.throttle = throttle_;
    f.brake = brake_;
    f.handbrake = handbrake_;
    f.drift = mode_ == DriveMode::Drift;
    f.now = time_;
    f.dt = dt;
    f.collision_age = human_driver_ ? static_cast<float>(double(time_) - last_collision_time_) : -1.0f;
    f.top_speed = measure_.top_speed;
    steering_.update(f, info_.steering_ratio);
}

// PhysicsMover::RefreshCarState 0x4789d0 und die Darstellungswerte.
void Vehicle::refresh_state() {
    forward_speed_ = dot(body_.vel, body_.axis[0]);
    frame_slip_ = slip_angle();
    frame_yaw_ = body_.omega.z;  // CarState+0x98
    frame_velocity_ = body_.vel;
    for (int k = 0; k < 3; ++k) frame_axis_[k] = body_.axis[k];
    int on = 0;
    for (size_t i = 0; i < 4; ++i) {
        const Wheel& w = w_[i];
        on += w.in_contact ? 1 : 0;
        WheelState& v = view_[i];
        v.contact = w.contact;
        v.hub = w.hub;
        v.grounded = w.in_contact;
        v.surface = w.surface;
        v.load = w.load;
        v.compression = w.x;
        v.steer = sim::atan2(w.local_axis[0].y, w.local_axis[0].x);
        v.slip_angle = w.slip_angle;
        v.slip_speed = w.slip;
        v.spin_rate = w.omega;
        v.spin_angle = w.angle;
        v.grip_scale = w.grip_scale;
        v.grip_use = w.grip_use;
        v.sliding = w.sliding;
        v.locked = w.locked != 0;
        v.force_x = w.fx;
        v.force_y = w.fy;
        // CarState+0x384/+0x388: max |Längsschlupf| / 6 (0x6ffe50), höchstens 1.
        v.skid = w.in_contact ? std::min(std::fabs(w.slip) / 6.0f, 1.0f) : 0.0f;
    }
    wheels_on_ground_ = on;
}

// ---------------------------------------------------------------------------------------------------------------
// Abfragen

Vec3 Vehicle::position() const {
    Vec3 cg;
    to_world(info_.cg_offset, cg);
    return body_.pos - cg;
}

float Vehicle::heading() const {
    return sim::atan2(body_.axis[0].y, body_.axis[0].x);
}

void Vehicle::glide(Vec3 position, float heading, float speed, bool in_gear) {
    reset(position, heading);
    body_.vel = body_.axis[0] * speed;
    body_.momentum = body_.vel * body_.mass;
    if (!in_gear) return;
    // Kleinster Vorwärtsgang, dessen Drehzahl unter dem Schaltpunkt liegt (Rechnung wie measure_performance).
    const TransmissionInfo& t = info_.transmission;
    const float split = t.rear_drive_split;
    const float radius = split * info_.wheels[2].radius + (1.0f - split) * info_.wheels[0].radius;
    const float shaft = speed / radius * ((1.0f - split) * t.final_drive_front + split * t.final_drive_rear);
    int gear = 2;
    while (gear < t.gear_count + 1 &&
           shaft * t.ratios[size_t(gear)] * kRadPerSecToRpm >= drivetrain_.up_rpm[size_t(gear)])
        ++gear;
    drivetrain_.gear = drivetrain_.target = gear;
    drivetrain_.state = 3;
    drivetrain_.clutch = 1;
    engine_.omega = clampf(shaft * t.ratios[size_t(gear)], info_.engine.idle_rpm * kRpmToRadPerSec,
                           info_.engine.redline_rpm * kRpmToRadPerSec);
    for (Wheel& w : w_) w.omega = speed / w.radius;
    refresh_state();
}

float Vehicle::speed() const {
    return length(body_.vel);
}

float Vehicle::forward_speed() const {
    return dot(body_.vel, body_.axis[0]);
}

// CarState::GetSlipAngle 0x464ed0: Blickrichtung minus Richtung der Geschwindigkeit, in (-pi, pi].
float Vehicle::slip_angle() const {
    if (body_.vel.x == 0 && body_.vel.y == 0) return 0;
    return wrap_pi(heading() - sim::atan2(body_.vel.y, body_.vel.x));
}

float Vehicle::rpm() const {
    return engine_.omega * kRadPerSecToRpm;
}

// 0x46e621..0x46e644: (i_g / i_{g-1}) * 0x46d700(g - 1, cl = 1) - 200. Mit cl = 1 nimmt 0x46d700 als Versatz die
// untere Grenze +0xc8 (0x6fff30 = -100), nicht den zufälligen Versatz +0x78.
float Vehicle::downshift_floor_rpm(int gear) const {
    const int g = gear + 1;
    if (g < 3 || g > info_.transmission.gear_count + 1) return 0;
    const TransmissionInfo& t = info_.transmission;
    const float up_prev =
        std::min(kUpOffsetMin + drivetrain_.up_rpm[static_cast<size_t>(g - 1)], info_.engine.redline_rpm);
    return (t.ratios[static_cast<size_t>(g)] / t.ratios[static_cast<size_t>(g - 1)]) * up_prev - kDownShiftMargin;
}

float Vehicle::shift_up_rpm(int gear) const {
    const int g = gear + 1;
    if (g < 1 || g > info_.transmission.gear_count + 1) return 0;
    return drivetrain_.up_rpm[static_cast<size_t>(g)];
}

Mat4 Vehicle::world_matrix() const {
    Mat4 m = Mat4::identity();
    for (int r = 0; r < 3; ++r) {
        m.m[r][0] = body_.axis[r].x;
        m.m[r][1] = body_.axis[r].y;
        m.m[r][2] = body_.axis[r].z;
    }
    const Vec3 p = position();
    m.m[3][0] = p.x;
    m.m[3][1] = p.y;
    m.m[3][2] = p.z;
    return m;
}

Mat4 Vehicle::wheel_matrix(int i) const {
    const Wheel& w = w_[static_cast<size_t>(i)];
    Mat4 m = Mat4::identity();
    for (int r = 0; r < 3; ++r) {
        m.m[r][0] = w.world_axis[r].x;
        m.m[r][1] = w.world_axis[r].y;
        m.m[r][2] = w.world_axis[r].z;
    }
    m.m[3][0] = w.hub.x;
    m.m[3][1] = w.hub.y;
    m.m[3][2] = w.hub.z;
    return m;
}

// Stoß wie Contact::ResolveImpulse 0x46bae0 mit den Stoßwerten von CarCollisionBody:
//   Stoßzahl max(0.1, 0.1) (vtable+0x6c, 0x466900 -> 0x6cc7b8), j = -(1 + e) vn / Summe der Körperterme
//   1/m + n·((I⁻¹(r×n))×r) (CarCollisionBody 0x46a080: 1/m höchstens 1/1.85 (0x6b727c), 0x46a0c0: I⁻¹ mal 0.4
//   (0x6b7280); Streckenpolygon 0), mindestens 0.3 / größtes 1/m (0x70009c). Reibung max(0.3, 0.3) (0x466910 ->
//   0x6cc7b4) mal j gegen die Gleitrichtung, unter 1 m/s Gleiten (0x7000a8) anteilig, unter 1e-5 (0x6ccb7c) keine.
//   Gegen Streckenpolygone (Typ 1) senkrechter Anteil mal 0.25 (0x6b7268), nicht nach unten.
//   Nicht nachgebaut: Sonderfall Reibung 0.1 (0x46c09b), Wiederholung über mehrere Kontaktpunkte, Streifen (nur
//   gegen Körpertyp 3, 0x46c620).
namespace {
constexpr float kRestitution = 0.1f;        // 0x6cc7b8
constexpr float kCollisionFriction = 0.3f;  // 0x6cc7b4
constexpr float kMinMass = 1.85f;           // 0x6b727c
constexpr float kInertiaScale = 0.4f;       // 0x6b7280 (1.0 nach einem Unfall, car+0x38 == 1)
constexpr float kMinDeltaV = 0.3f;          // 0x70009c
constexpr float kFullFrictionSpeed = 1.0f;  // 0x7000a8
constexpr float kNoFrictionSpeed = 1e-5f;   // 0x6ccb7c
constexpr float kVerticalScale = 0.25f;     // 0x6b7268
constexpr float kWallThickness = 1.0f;      // 0x6b7270, depth of the body of a wall polygon

// Stoß aus Normalgeschwindigkeit vn (< 0), Tangente t, Nenner und größtem 1/m.
Vec3 contact_impulse(Vec3 n, float vn, Vec3 t, float denom, float max_inv_mass) {
    const float j = std::max(-(1.0f + kRestitution) * vn / denom, kMinDeltaV / max_inv_mass);
    Vec3 impulse = n * j;
    const float vt = length(t);
    if (vt > kNoFrictionSpeed) {
        float jt = kCollisionFriction * j;
        if (vt < kFullFrictionSpeed) jt = jt / kFullFrictionSpeed * vt;
        impulse = impulse + t * (-1.0f / vt * jt);
    }
    return impulse;
}
}  // namespace

float Vehicle::collision_inv_mass() const {
    return std::min(body_.inv_mass, 1.0f / kMinMass);
}

float Vehicle::collision_inertia_scale() const {
    return reset_state_ == 1 ? 1.0f : kInertiaScale;  // 0x6b7280: 1.0 after an impact (car+0x38 == 1)
}

float Vehicle::collision_term(Vec3 r, Vec3 n) const {
    return collision_inv_mass() + dot(n, cross(omega_from(cross(r, n)) * collision_inertia_scale(), r));
}

// CarCollisionBody::ApplyImpulse 0x46a260: Impuls mal min(1, (1/1.85) / (1/m)), dann RigidBody 0x584f60: Impuls auf
// 1000 begrenzt, Drehstoß r × J auf 10 begrenzt und mal 0.4 (1.0 nach einem Unfall).
void Vehicle::apply_collision_impulse(Vec3 r, Vec3 impulse) {
    impulse = impulse * (collision_inv_mass() / body_.inv_mass);
    const float il = length(impulse);
    hits_.add({to_body(body_.pos + r - position()), il});
    if (il > kImpulseClamp) impulse = impulse * (kImpulseClamp / il);
    Vec3 ang = cross(r, impulse);
    const float al = length(ang);
    if (al > kAngularImpulseClamp) ang = ang * (kAngularImpulseClamp / al);
    body_.momentum = body_.momentum + impulse;
    body_.ang_momentum = body_.ang_momentum + ang * collision_inertia_scale();
    body_.vel = body_.momentum * body_.inv_mass;
    body_.omega = omega_from(body_.ang_momentum);
}

void Vehicle::shift_horizontal(Vec3 d) {
    d.z = 0;
    body_.pos = body_.pos + d;
    for (Wheel& w : w_) {
        w.hub = w.hub + d;
        w.contact = w.contact + d;
    }
}

Vec3 Vehicle::to_body(Vec3 w) const {
    return {dot(w, body_.axis[0]), dot(w, body_.axis[1]), dot(w, body_.axis[2])};
}

bool Vehicle::wall_contact(const Vec3* corners, int count, Vec3 face_normal, WallContact& out) const {
    // A wall counts from the front only: the sphere test 0x467390 reports "apart" while the car's centre of mass is
    // behind the face, so its bodies never get to the distance test. Without this a car hits the far side of a pillar.
    if (dot(face_normal, body_.pos - corners[0]) <= 0) return false;
    std::array<Vec3, 4> local{};
    for (int i = 0; i < count; ++i) local[static_cast<size_t>(i)] = to_body(corners[i] - body_.pos);
    const Vec3 n = to_body(face_normal);
    const ConvexHull slab = ConvexHull::slab(local.data(), count, n, kWallThickness);
    HullPush push;
    if (!hull_overlap(*hull_, slab, to_body({0, 0, 1}), push)) return false;

    // Where the impulse acts: the points of the car that are furthest in the wall. A wall end or a post may stick
    // into the side of the car, then those points lie outside the wall and the part of its face inside the car counts.
    float least = 1e9f;
    for (const Vec3& p : hull_->points) least = std::min(least, dot(p, push.dir));
    Vec3 point;
    int found = 0;
    for (const Vec3& p : hull_->points)
        if (dot(p, push.dir) < least + 0.02f) point = point + p, ++found;
    point = point * (1.0f / static_cast<float>(found));
    if (!slab.contains(point - n * dot(point - local[0], n), 0.05f)) {
        const std::vector<Vec3> inside = clip_to_hull({local.begin(), local.begin() + count}, *hull_);
        if (!inside.empty()) {
            point = {};
            for (const Vec3& p : inside) point = point + p;
            point = point * (1.0f / static_cast<float>(inside.size()));
        }
    }
    out.depth = push.depth;
    to_world(push.dir, out.normal);
    to_world(point, out.point);
    return true;
}

// Wall: push out horizontally, then the impulse against a track polygon (mass 0) at the contact point.
float Vehicle::resolve_contact(Vec3 normal, float depth, const Vec3* point) {
    Vec3 n = {normal.x, normal.y, 0};
    const float len = length(n);
    if (len < 0.1f || depth <= 0) return 0;
    last_collision_time_ = double(time_);  // CarCollisionBody+0x14c
    ++collision_contacts_;                 // [car+0x3c]+0x1c (CollisionBodyWitness 0x467220)
    n = n * (1 / len);
    shift_horizontal(n * depth);
    Vec3 r;
    if (point) {
        r = *point;
    } else {
        const Vec3 dir = to_body(n);
        float least = 1e9f;
        for (const Vec3& p : hull_->points) least = std::min(least, dot(p, dir));
        Vec3 sum;
        int count = 0;
        for (const Vec3& p : hull_->points)
            if (dot(p, dir) < least + 0.05f) sum = sum + p, ++count;
        to_world(sum * (1.0f / static_cast<float>(count)), r);
    }
    const Vec3 vp = body_.vel + cross(body_.omega, r);
    const float vn = dot(vp, n);
    float j = 0;
    if (vn < 0) {
        Vec3 impulse = contact_impulse(n, vn, vp - n * vn, collision_term(r, n), collision_inv_mass());
        impulse.z = std::max(impulse.z * kVerticalScale, 0.0f);
        j = length(impulse);
        BodyContact contact;
        contact.point = body_.pos + r;
        contact.velocity = body_.vel;
        contact.impulse = j;
        contact.sliding = length(vp - n * vn);
        contacts_.add(contact);
        apply_collision_impulse(r, impulse);
    }
    refresh_state();
    return j;
}

// Car against car: the hulls of both (hull_overlap), each moved half the way apart, contact point = mean of the
// vertices inside the other body. The impulse between two CarCollisionBody is the one above without the vertical
// factor, which counts against track polygons only.
bool Vehicle::collide(Vehicle& a, Vehicle& b, float* impulse_out) {
    if (impulse_out) *impulse_out = 0;
    const Vec3 apart = b.body_.pos - a.body_.pos;
    const float reach = a.hull_->radius + b.hull_->radius;
    if (dot(apart, apart) > reach * reach) return false;
    // b seen from a's body axes
    const Vec3 axes[3] = {a.to_body(b.body_.axis[0]), a.to_body(b.body_.axis[1]), a.to_body(b.body_.axis[2])};
    const ConvexHull other = b.hull_->placed(axes, a.to_body(apart));
    HullPush push;
    if (!hull_overlap(*a.hull_, other, a.to_body({0, 0, 1}), push)) return false;
    Vec3 n;
    a.to_world(push.dir, n);  // from b to a
    n.z = 0;
    n = normalize(n);

    a.last_collision_time_ = double(a.time_);
    b.last_collision_time_ = double(b.time_);
    ++a.collision_contacts_;  // [car+0x3c]+0x1c
    ++b.collision_contacts_;
    Vec3 sum;
    int count = 0;
    for (const Vec3& p : a.hull_->points)
        if (other.contains(p, 0)) sum = sum + p, ++count;
    for (const Vec3& p : other.points)
        if (a.hull_->contains(p, 0)) sum = sum + p, ++count;
    if (!count) {  // edge against edge: between the two furthest points
        Vec3 pa = a.hull_->points.front(), pb = other.points.front();
        for (const Vec3& p : a.hull_->points)
            if (dot(p, push.dir) < dot(pa, push.dir)) pa = p;
        for (const Vec3& p : other.points)
            if (dot(p, push.dir) > dot(pb, push.dir)) pb = p;
        sum = pa + pb;
        count = 2;
    }
    Vec3 point;
    a.to_world(sum * (1.0f / static_cast<float>(count)), point);
    point = point + a.body_.pos;

    a.shift_horizontal(n * (push.depth * 0.5f));
    b.shift_horizontal(n * (-push.depth * 0.5f));
    const Vec3 ra = point - a.body_.pos, rb = point - b.body_.pos;
    const Vec3 vrel = (a.body_.vel + cross(a.body_.omega, ra)) - (b.body_.vel + cross(b.body_.omega, rb));
    const float vn = dot(vrel, n);
    float hit = 0;
    if (vn < 0) {
        const float denom = a.collision_term(ra, n) + b.collision_term(rb, n);
        const float max_inv = std::max(a.collision_inv_mass(), b.collision_inv_mass());
        const Vec3 impulse = contact_impulse(n, vn, vrel - n * vn, denom, max_inv);
        hit = length(impulse);
        if (impulse_out) *impulse_out = hit;
        BodyContact contact;
        contact.point = point;
        contact.velocity = length(a.body_.vel) >= length(b.body_.vel) ? a.body_.vel : b.body_.vel;
        contact.impulse = hit;
        contact.sliding = length(vrel - n * vn);
        contact.with_car = true;
        a.contacts_.add(contact);
        // 0x46bae0 calls 0x465830 -> 0x465d00 (0x46c3ee) before it applies the impulse (0x46c5d2), so the crashing
        // hit already turns the cars with the factor of state 1.
        if (hit >= kCrashImpulse) {
            if (a.reset_state_ == 0) a.reset_state_ = 1;
            if (b.reset_state_ == 0) b.reset_state_ = 1;
        }
        a.apply_collision_impulse(ra, impulse);
        b.apply_collision_impulse(rb, impulse * -1.0f);
    }
    a.refresh_state();
    b.refresh_state();
    return true;
}

}  // namespace nfsu
