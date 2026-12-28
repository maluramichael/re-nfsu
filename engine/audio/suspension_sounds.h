#pragma once
// The thud of the player's car when it lands after a jump and when its suspension hits the bump stops. Speed.exe 1.4
// 0x526db0 (when it lands), 0x526b50 (landing), 0x526c70 (bottoming out); docs/module-audio.md. How loud and how high a
// hit sounds is worked out from its strength by the program in the bank (sound_patch.h).
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class SuspensionSounds {
public:
    // rules: the program of the bank for IMPACT_WORLD, silent without it.
    SuspensionSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed)
        : rules_(std::move(rules)), random_(seed) {}
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Hit {
        int sample = 0;      // index in the samples of the class
        int volume = 0;      // 0..0x7fff
        float strength = 0;  // 0..1
    };

    void play(HeldShot& shot, const Hit& hit, std::vector<SoundCommand>& out);
    void land(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void bottom_out(const RaceSoundInput& in, std::vector<SoundCommand>& out);

    std::shared_ptr<const SoundPatch> rules_;
    SoundRandom random_;
    HeldShot landing_{LoopChannel::Landing}, bump_stop_{LoopChannel::BottomOut};
    float in_air_ = 0;     // s
    float impulses_ = -1;  // RaceSoundInput::bottom_out_total of the last frame, -1 before the first
};

}  // namespace nfsu::audio
