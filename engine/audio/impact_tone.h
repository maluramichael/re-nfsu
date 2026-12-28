#pragma once
// How a hit on the world sounds, by the program of its bank (class IMPACT_WORLD of IMPACT_MB.abk, sound_patch.h).
// Speed.exe 1.4: 0x5259e0; docs/module-audio.md.
#include <cstdint>
#include <memory>

#include "audio/sound_loop.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {

struct ImpactHit {
    int sample = 0;      // index in the samples of the class
    int volume = 0;      // 0..0x7fff
    float strength = 0;  // 0..1
};

// Volume and pitch from the strength, in the middle. seed: for the pitch, a little different each time.
LoopTone impact_tone(const std::shared_ptr<const SoundPatch>& world_impact, const ImpactHit& hit, uint32_t seed);

}  // namespace nfsu::audio
