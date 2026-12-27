#include "audio/exhaust_pops.h"

#include <algorithm>

namespace nfsu::audio {
namespace {

constexpr float kThrottleOff = 0.3f;                 // 0x6ccac0
constexpr float kMinRpm = 2000, kAudibleRpm = 3000;  // 0x6b6608, 0x6ccb68
constexpr float kWaitMin = 0.05f, kWaitMax = 1.5f;   // 0x6b65f0, 0x6b65f4
constexpr float kFirstWait = 0.2f;                   // 0x6b65ec
constexpr float kFullWaitRpm = 8000;                 // curve 0x705944
constexpr float kLoudestRpm = 9000;                  // 0x6ccc7c
constexpr float kFullVolume = 32767;
constexpr float kQuietFrom = 18000, kQuietTo = 31500;      // 0x6b65f8, 0x6b6600: standard engine
constexpr float kLoudFrom = 27000, kLoudTo = kFullVolume;  // and a tuned one
constexpr int kSamples = 5;

}  // namespace

void ExhaustPops::pop(float rpm, std::vector<SoundCommand>& out) {
    next_ = (next_ + 1) % kSamples;
    if (rpm < kAudibleRpm) return;
    const float volume = random_.between(loud_ ? kLoudFrom : kQuietFrom, loud_ ? kLoudTo : kQuietTo) / kFullVolume;
    out.push_back({SoundOp::Shot,
                   LoopChannel{},
                   {Bank::Exhaust, static_cast<uint8_t>(next_ + 1)},
                   (std::min)(1.0f, volume * rpm / kLoudestRpm),
                   1.0f,
                   0.0f});
}

void ExhaustPops::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (in.throttle > kThrottleOff || in.rpm <= kMinRpm) {
        waiting_ = false;
        return;
    }
    if (!waiting_) {
        waiting_ = true;
        wait_ = random_.between(kWaitMin, kWaitMax) + kFirstWait;
        return;
    }
    wait_ -= dt;
    if (wait_ >= 0) return;
    pop(in.rpm, out);
    wait_ = random_.between(kWaitMin, kWaitMax) * (std::min)(1.0f, in.rpm / kFullWaitRpm);
}

}  // namespace nfsu::audio
