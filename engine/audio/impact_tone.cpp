#include "audio/impact_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kFullStrength = 127;  // 0x6ccb34
constexpr float kLevel = 0.7f;        // own value: next to the engines in our mixer

}  // namespace

LoopTone impact_tone(const std::shared_ptr<const SoundPatch>& world_impact, const ImpactHit& hit, uint32_t seed) {
    PatchState state(world_impact, seed);
    state.set(ImpactParam::Volume, hit.volume);
    state.set(ImpactParam::Pitch, kPatchPitchUnit);
    state.set(ImpactParam::Sample, hit.sample);
    state.set(ImpactParam::Strength, static_cast<int>(kFullStrength * hit.strength));
    state.tick(kPatchTickMs);  // nothing in this program changes later
    const PatchVoice& v = state.voices().front();
    LoopTone tone;
    tone.sample = {Bank::Impact, static_cast<uint8_t>(v.slot)};
    tone.volume = v.on ? kLevel * static_cast<float>(v.volume) / static_cast<float>(kPatchFullVolume) : 0.0f;
    tone.pitch = static_cast<float>(v.pitch) / static_cast<float>(kPatchPitchUnit);
    return tone;
}

}  // namespace nfsu::audio
