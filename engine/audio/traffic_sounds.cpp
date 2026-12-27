#include "audio/traffic_sounds.h"

#include <algorithm>
#include <cmath>

#include "audio/engine_sound.h"

namespace nfsu::audio {
namespace {

constexpr float kFullVolume = 32767;
constexpr float kPi = 3.14159265f;
constexpr float kPause = 3;  // s, 0x6cc7ac

// Rush (0x525480).
constexpr float kRushReach = 5;                          // m
constexpr float kRushFrom = 25, kRushFull = 100;         // m/s between the cars, 0x6b669c, 0x6b66a0
constexpr float kRushVolume = 12000, kRushLoud = 25000;  // 0x6f4f04, 0x6f4f00
constexpr float kRushPitch = 3400 / 4096.f, kRushHigh = 4500 / 4096.f;
constexpr int kRushSamples = 3;

// Horn (0x5251e0, 0x524bb0).
constexpr float kHornReach = 30, kHornSpeed = 25;     // 0x6b6698, 0x6b669c
constexpr float kHornChance = 0.3f, kHornSoon = 5;    // 0x6b66b0, 0x6b66a4: after 5 s without one the next is certain
constexpr float kHornShort = 1.2f, kHornLong = 4;     // s, 0x6b66ac, 0x6b66a8
constexpr float kHornFade = 0.15f;                    // s, 0x524f07
constexpr float kHornVolume = 32500;                  // 0x6f4efc
constexpr float kNotBehind = -0.642788f;              // cosine of 0x5c71, 130 degrees
constexpr float kOncoming = -0.342020f;               // cosine of 0x4e38, 110 degrees
constexpr uint8_t kHornSlot = 6, kLargeHornSlot = 8;  // two car horns, one of trucks and buses

Vec3 unit(const Vec3& v) {
    const float n = std::sqrt(dot(v, v));
    return n > 0 ? v * (1 / n) : Vec3{};
}

float meters(const Vec3& a, const Vec3& b) {
    const Vec3 d = a - b;
    return std::sqrt(dot(d, d));
}

// Angle from the view direction, positive to the left.
float heard_angle(const RaceSoundInput& in, const Vec3& from) {
    const Vec3 way = from - in.ear;
    return std::remainder(std::atan2(way.y, way.x) - std::atan2(in.look.y, in.look.x), 2 * kPi);
}

// The car comes towards the player and has them in front of it.
bool sees_player(const StreetCar& car, const RaceSoundInput& in) {
    const Vec3 heading = unit(car.velocity);
    return dot(unit(in.position - car.position), heading) >= kNotBehind && dot(unit(in.forward), heading) <= kOncoming;
}

}  // namespace

void TrafficSounds::rush(size_t i, const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    const StreetCar& car = in.traffic[i];
    if (clock_ < cars_[i].quiet_until || meters(car.position, in.position) > kRushReach) return;
    const float apart = meters(car.velocity, in.velocity);
    if (apart <= kRushFrom) return;
    const float t = (std::min)(1.0f, (apart - kRushFrom) / (kRushFull - kRushFrom));
    const auto slot = static_cast<uint8_t>(1 + random_.below(kRushSamples));
    out.push_back({SoundOp::Shot,
                   LoopChannel{},
                   {Bank::Street, slot},
                   (kRushVolume + (kRushLoud - kRushVolume) * t) / kFullVolume,
                   kRushPitch + (kRushHigh - kRushPitch) * t,
                   -std::sin(heard_angle(in, car.position))});
    cars_[i].quiet_until = clock_ + kPause;
}

void TrafficSounds::consider_horn(size_t i, const RaceSoundInput& in) {
    const StreetCar& car = in.traffic[i];
    if (horn_for_ > 0 || clock_ < cars_[i].next_horn || dot(in.velocity, in.velocity) <= kHornSpeed * kHornSpeed)
        return;
    if (meters(car.position, in.position) > kHornReach || !sees_player(car, in)) return;
    if (random_.between(0, 1) >= kHornChance && clock_ <= last_horn_ + kHornSoon) {
        cars_[i].next_horn = clock_ + kPause;
        return;
    }
    horn_car_ = i;
    horn_slot_ = car.large ? kLargeHornSlot : static_cast<uint8_t>(kHornSlot + random_.below(2));
    horn_for_ = random_.between(kHornShort, kHornLong) + kHornFade;
    horn_distance_ = -1;
    last_horn_ = clock_;
    cars_[i].next_horn = clock_ + horn_for_ + kPause;
}

void TrafficSounds::sound_horn(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    LoopTone tone;
    if (horn_for_ > 0 && horn_car_ < in.traffic.size()) {
        const Vec3 at = in.traffic[horn_car_].position;
        const float distance = meters(at, in.ear), angle = heard_angle(in, at);
        tone.sample = {Bank::Street, horn_slot_};
        tone.volume = kHornVolume / kFullVolume * engine_distance_volume(distance, angle) *
                      (std::min)(1.0f, horn_for_ / kHornFade);
        if (horn_distance_ >= 0 && dt > 0) tone.pitch = engine_doppler((distance - horn_distance_) / dt);
        tone.pan = -std::sin(angle);
        horn_distance_ = distance;
        horn_for_ -= dt;
    }
    horn_.set(tone, out);
}

void TrafficSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    clock_ += dt;
    cars_.resize(in.traffic.size());
    for (size_t i = 0; i < in.traffic.size(); ++i) {
        rush(i, in, out);
        consider_horn(i, in);
    }
    sound_horn(in, dt, out);
}

}  // namespace nfsu::audio
