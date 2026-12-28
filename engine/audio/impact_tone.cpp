#include "audio/impact_tone.h"

#include "audio/voice_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kFullStrength = 127;  // 0x6ccb34

}  // namespace

LoopTone impact_tone(const std::shared_ptr<const SoundPatch>& world_impact, const ImpactHit& hit, uint32_t seed) {
    PatchState state(world_impact, seed);
    state.set(ImpactParam::Volume, hit.volume);
    state.set(ImpactParam::Pitch, kPatchPitchUnit);
    state.set(ImpactParam::Sample, hit.sample);
    state.set(ImpactParam::Strength, static_cast<int>(kFullStrength * hit.strength));
    state.tick(kPatchTickMs);  // nothing in this program changes later
    return voice_tone(state.voices().front(), Bank::Impact);
}

}  // namespace nfsu::audio
