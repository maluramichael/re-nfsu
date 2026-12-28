#include "audio/suspension_sounds.h"

#include <algorithm>

namespace nfsu::audio {
namespace {

constexpr float kShortestJump = 0.1f;                     // s, 0x6b65e8
constexpr float kSoftest = 0.4f;                          // ramp 0x7058f0: 0.4..1 stays as it is
constexpr float kLandingVolume = 29500 / 32767.f;         // 0x6f4ed0
constexpr float kBottomOutVolume = 25000 / 32767.f;       // 0x6f4ec8
constexpr float kLevel = 0.7f;                            // own value: next to the hits on a wall in our mixer
constexpr uint8_t kLandingSlot = 13, kBottomOutSlot = 1;  // index 12 and 0..2 of IMPACT_WORLD
constexpr int kBottomOutSamples = 3;
constexpr int kWheelsToBottomOut = 3;  // 0x428bde

int wheels_on_ground(const RaceSoundInput& in) {
    return static_cast<int>(
        std::count_if(in.wheels.begin(), in.wheels.end(), [](const WheelSound& w) { return w.grounded; }));
}

}  // namespace

void SuspensionSounds::land(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    const int grounded = wheels_on_ground(in);
    if (grounded == 0) in_air_ += dt;
    int front = 0;
    float strength = 0;
    for (const WheelSound& w : in.wheels) {
        if (!w.front || !w.grounded) continue;
        ++front;
        strength += std::clamp(w.compression, kSoftest, 1.0f) / 2;
    }
    if (front == 2 && in_air_ > kShortestJump) {
        landing_.play({{Bank::Impact, kLandingSlot}, kLevel * kLandingVolume * strength, 1, 0}, out);
        in_air_ = 0;
    }
    if (grounded == static_cast<int>(in.wheels.size())) in_air_ = 0;
}

void SuspensionSounds::bottom_out(const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    const float impulse = impulses_ < 0 ? 0 : in.bottom_out_total - impulses_;
    impulses_ = in.bottom_out_total;
    const float range = in.bottom_out_full - in.bottom_out_from;
    if (range <= 0 || impulse <= in.bottom_out_from || wheels_on_ground(in) < kWheelsToBottomOut) return;
    const float strength = (std::min)(1.0f, (impulse - in.bottom_out_from) / range);
    const auto slot = static_cast<uint8_t>(kBottomOutSlot + random_.below(kBottomOutSamples));
    bump_stop_.play({{Bank::Impact, slot}, kLevel * kBottomOutVolume * strength, 1, 0}, out);
}

void SuspensionSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    landing_.hold(dt, out);
    bump_stop_.hold(dt, out);
    land(in, dt, out);
    bottom_out(in, out);
}

void SuspensionSounds::mute(std::vector<SoundCommand>& out) const {
    landing_.mute(out);
    bump_stop_.mute(out);
}

}  // namespace nfsu::audio
