#include "audio/wind_noise.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <utility>

#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr float kHalfPi = 1.57079633f;
constexpr float kTurn = 4 * kHalfPi;
constexpr float kSlowest = 2, kFullSpeed = 58, kBelowFull = 0.05f;  // m/s, 0x6b63c0, 0x6b63c4, 0x6cc964
constexpr float kFarthest = 65, kClosest = 14.01f;                  // m, 0x6b63bc, 0x416028f6 at 0x526332
constexpr float kFirstAngle = 1280 / 65536.f * kTurn;               // from straight ahead, 0x53580e
constexpr float kAngleRange = 19200 / 65536.f * kTurn;              // 0x6ccbf0
constexpr float kNear = 1, kReach = 65;                             // m, preset 0x6f4c70
constexpr float kOutside = 11000 / 32767.f;                         // not from the hood camera, 0x535d8c
constexpr float kLevel = 0.6f;                                      // own value, next to the engines of our mixer

constexpr float kSpeedParam = 1040;  // at full speed, 0x6ccbf4
constexpr float kAzimuthTurn = 65536;
constexpr size_t kMostVoices = 6;  // channels Wind1 to Wind6

// Crossing.
constexpr float kSweepSpeed = 18.8f, kFastestSweep = 70;  // m/s, 0x6b63d4, 0x6b63c8
constexpr float kSmallest = 13.99f;                       // m, radius of a sphere that counts, 0x6ccb58
// The original takes the step of one millisecond in every frame, so the points hardly move while the car goes on.
constexpr float kDriftShare = 0.06f;  // 60 frames of 1 ms per second

float speed_share(float speed) {
    return (speed > kFullSpeed ? kFullSpeed - kBelowFull : (std::max)(speed, kSlowest)) / kFullSpeed;
}

Vec3 turned(const Vec3& v, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {v.x * c - v.y * s, v.x * s + v.y * c, 0};
}

// Where the wind of a side comes from while the car drives on.
Vec3 beside_car(const RaceSoundInput& in, float sign) {
    const float share = speed_share(in.speed);
    float away = (1 - share) * kFarthest;
    if (away < kClosest) away = 1.01f * kClosest;  // 0x6b63d0
    return in.position + turned(in.forward, sign * (kFirstAngle + kAngleRange * share)) * away;
}

float length(const Vec3& v) {
    return std::sqrt(dot(v, v));
}

// Square of a cosine from 1 m to 65 m (curve 2 of 0x52e060).
float loudness(float meters) {
    const float c = std::cos(std::clamp((meters - kNear) / (kReach - kNear), 0.0f, 1.0f) * kHalfPi);
    return c * c;
}

}  // namespace

WindNoise::WindNoise(const std::vector<SoundSphere>& spheres, std::shared_ptr<const SoundPatch> rules, uint32_t seed) {
    if (rules) {
        for (size_t i = 0; i < (std::min)(rules->voice_count(), kMostVoices); ++i)
            loops_.emplace_back(static_cast<LoopChannel>(static_cast<size_t>(LoopChannel::Wind1) + i));
        rules_.emplace(std::move(rules), seed);
    }
    std::copy_if(spheres.begin(), spheres.end(), std::back_inserter(crossings_), [](const SoundSphere& s) {
        return s.kind == SoundSphere::Kind::Intersection && s.radius > kSmallest;
    });
}

void WindNoise::aim(Side& side, const Vec3& to, float speed) {
    const Vec3 way = to - side.point;
    side.rest = (length(way) + 1) / speed;
    side.drift = way * (kDriftShare / side.rest);
}

void WindNoise::start_sweep(const Vec3& crossing, const RaceSoundInput& in) {
    sweeping_ = true;
    for (Side& side : sides_) {
        side.point = beside_car(in, side.sign);
        side.returning = false;
        aim(side, crossing + turned(in.forward, side.sign * kHalfPi) * kClosest, (std::min)(in.speed, kFastestSweep));
    }
}

void WindNoise::sweep(const RaceSoundInput& in, float dt) {
    bool back = true;
    for (Side& side : sides_) {
        side.rest -= dt;
        side.point = side.point + side.drift * dt;
        if (side.rest <= 0 && !side.returning) {
            aim(side, beside_car(in, side.sign), std::clamp(in.speed, kSlowest, kFastestSweep));
            side.returning = true;
        }
        back = back && side.returning && side.rest <= 0;
    }
    if (back) sweeping_ = false;
}

void WindNoise::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (sweeping_) {
        sweep(in, dt);
    } else if (in.speed >= kSweepSpeed) {
        const auto crossing = std::find_if(crossings_.begin(), crossings_.end(),
                                           [&](const SoundSphere& s) { return s.contains(in.position); });
        if (crossing != crossings_.end()) start_sweep(crossing->centre, in);
    }
    if (rules_) blow(*rules_, in, dt, out);
}

void WindNoise::blow(PatchState& rules, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    const float share = speed_share(in.speed);
    const float volume = static_cast<float>(kPatchFullVolume) * share * (in.hood ? 1.0f : kOutside);
    rules.set(WindParam::Speed, static_cast<int>(kSpeedParam * share));
    for (const Side& side : sides_) {
        const Vec3 at = sweeping_ ? side.point : beside_car(in, side.sign);
        const float turn = -heard_angle(in.ear, in.look, at) / kTurn;  // clockwise
        rules.set(side.volume, static_cast<int>(volume * loudness(length(at - in.ear))));
        rules.set(side.azimuth, static_cast<int>((turn - std::floor(turn)) * kAzimuthTurn));
    }
    rules.advance(dt);
    for (size_t i = 0; i < loops_.size(); ++i) {
        const PatchVoice& v = rules.voices()[i];
        LoopTone tone;
        tone.sample = {Bank::Wind, static_cast<uint8_t>(v.slot)};
        tone.volume = v.on ? kLevel * static_cast<float>(v.volume) / static_cast<float>(kPatchFullVolume) : 0.0f;
        tone.pitch = static_cast<float>(v.pitch) / static_cast<float>(kPatchPitchUnit);
        tone.pan = std::sin(static_cast<float>(v.azimuth) / kAzimuthTurn * kTurn);
        loops_[i].set(tone, out);
    }
}

void WindNoise::mute(std::vector<SoundCommand>& out) const {
    for (const SoundLoop& loop : loops_) loop.mute(out);
}

}  // namespace nfsu::audio
