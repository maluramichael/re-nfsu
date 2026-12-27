#include "physics/car_performance.h"

#include <algorithm>

#include "physics/ground.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr float kLowestBar = 0.03f;  // 0x6ccc58
constexpr size_t kTransmission = 6;  // path in UpgradeSpec

// Acceleration (0x5802c0): the measure up to 100 mph, nitrous and the transmission level.
constexpr float kAccelLow = 136.0f, kAccelHigh = 562.0f;  // 0x6b5bcc, 0x6b5bd0
constexpr float kAccelNitrous = 0.2f;                     // 0x6b5be8
constexpr float kAccelTransmission = 0.08f;               // 0x6b5bf0

// Top speed (0x5801b0) in mph.
constexpr float kMphPerMps = 2.237f;                      // 0x6cc9f0
constexpr float kSpeedLow = 128.0f, kSpeedHigh = 207.0f;  // 0x6b5bc4, 0x6b5bc8
constexpr float kSpeedNitrous = 0.175f;                   // 0x6b5bec

// Handling (0x580400): weights of the five parts, 0x6b5bf4 to 0x6b5c04.
constexpr float kGripWeight = 0.255f;
constexpr float kBrakeWeight = 0.225f;
constexpr float kStiffnessWeight = 0.265f;
constexpr float kMassWeight = 0.295f;
constexpr float kDriveWeight = 0.1f;
constexpr float kBrakeShare = 0.65f, kHandbrakeShare = 0.35f;  // 0x6cc834, 0x6cc830
constexpr float kBestRearDrive = 0.6f;                         // 0x6cca0c

float stiffness(const CarInfo& c) {
    const SuspensionInfo &front = c.suspension[0], &rear = c.suspension[1];
    return (rear.anti_roll + rear.spring + front.anti_roll + front.spring) * 0.25f;
}

float grip(const CarInfo& c) {
    return (c.rear_tire.sliding_friction + c.rear_tire.static_friction + c.front_tire.sliding_friction +
            c.front_tire.static_friction) *
           0.25f;
}

float brakes(const CarInfo& c) {
    return c.brakes.handbrake_torque * kHandbrakeShare + c.brakes.brake_torque * kBrakeShare;
}

float nitrous(const CarInfo& c) {
    return c.nitrous_strength * c.nitrous_seconds;
}

// Share of the rear wheels in the drive: 1 at the best share, 0.25 with front drive, 0 with rear drive (0x5804d6).
float drive_balance(float rear_share) {
    return rear_share > kBestRearDrive ? (1.0f - rear_share) * 2.5f : (rear_share + 0.2f) * 1.25f;
}

float bar(float value) {
    return std::clamp(value, kLowestBar, 1.0f);
}

}  // namespace

void ValueRange::include(float value) {
    low = std::min(low, value);
    high = std::max(high, value);
}

PerformanceLimits performance_limits(const std::vector<CarInfo>& cars) {
    PerformanceLimits limits;
    const auto include = [&limits](const CarInfo& c) {
        limits.stiffness.include(stiffness(c));
        limits.grip.include(grip(c));
        limits.brakes.include(brakes(c));
        limits.mass.include(c.mass);
        limits.nitrous.include(nitrous(c));
    };
    for (const CarInfo& stock : cars) {
        if (!stock.tuner) continue;
        include(stock);
        for (int level = 1; level <= 3; ++level) {
            UpgradeSpec spec = UpgradeSpec::all(level);
            spec.junkman.fill(true);
            include(upgraded(stock, spec));
        }
    }
    return limits;
}

CarPerformance car_performance(const CarInfo& stock, const UpgradeSpec& spec, const PerformanceLimits& limits) {
    const CarInfo car = upgraded(stock, spec);
    const FlatGround ground;
    const Vehicle vehicle(car, ground);
    const float boost = limits.nitrous.share(nitrous(car));

    CarPerformance out;
    out.acceleration = bar((vehicle.measure_to_100_mph() - kAccelLow) / (kAccelHigh - kAccelLow) *
                               (1.0f - (kAccelTransmission + kAccelNitrous)) +
                           boost * kAccelNitrous + float(spec.level[kTransmission]) / 3.0f * kAccelTransmission);
    out.top_speed = bar((vehicle.theoretical_top_speed() * kMphPerMps - kSpeedLow) / (kSpeedHigh - kSpeedLow) *
                            (1.0f - kSpeedNitrous) +
                        boost * kSpeedNitrous);
    out.handling = bar(limits.grip.share(grip(car)) * kGripWeight + limits.brakes.share(brakes(car)) * kBrakeWeight +
                       limits.stiffness.share(stiffness(car)) * kStiffnessWeight +
                       (1.0f - limits.mass.share(car.mass)) * kMassWeight +
                       drive_balance(car.transmission.rear_drive_split) * kDriveWeight);
    return out;
}

}  // namespace nfsu
