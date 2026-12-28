#include "audio/suspension_sounds.h"

#include <algorithm>

namespace nfsu::audio {
namespace {

constexpr float kShortestJump = 0.1f;                            // s, 0x6b65e8
constexpr float kSoftest = 0.4f;                                 // ramp 0x7058f0: 0.4..1 stays as it is
constexpr int kLandingVolume = 29500, kBottomOutVolume = 25000;  // 0x6f4ed0, 0x6f4ec8
constexpr int kLandingSample = 12, kBottomOutSamples = 3;        // 0x526c45, 0x526cee: any of the first three
constexpr float kFullStrength = 127;                             // 0x6ccb34
constexpr float kLevel = 0.7f;                                   // own value: next to the hits on a wall in our mixer
constexpr int kWheelsToBottomOut = 3;                            // 0x428bde

int wheels_on_ground(const RaceSoundInput& in) {
    return static_cast<int>(
        std::count_if(in.wheels.begin(), in.wheels.end(), [](const WheelSound& w) { return w.grounded; }));
}

}  // namespace

void SuspensionSounds::play(HeldShot& shot, const Hit& hit, std::vector<SoundCommand>& out) {
    if (!rules_) return;
    PatchState state(rules_, static_cast<uint32_t>(random_.below(INT32_MAX)));
    state.set(ImpactParam::Volume, hit.volume);
    state.set(ImpactParam::Pitch, kPatchPitchUnit);
    state.set(ImpactParam::Sample, hit.sample);
    state.set(ImpactParam::Strength, static_cast<int>(kFullStrength * hit.strength));
    state.tick(kPatchTickMs);  // nothing in this program changes later
    const PatchVoice& v = state.voices().front();
    const float volume = v.on ? kLevel * static_cast<float>(v.volume) / static_cast<float>(kPatchFullVolume) : 0.0f;
    const float pitch = static_cast<float>(v.pitch) / static_cast<float>(kPatchPitchUnit);
    shot.play({{Bank::Impact, static_cast<uint8_t>(v.slot)}, volume, pitch, 0}, out);
}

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
        play(landing_, {kLandingSample, kLandingVolume, strength}, out);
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
    play(bump_stop_, {random_.below(kBottomOutSamples), kBottomOutVolume, strength}, out);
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
