#pragma once
// The thud of the player's car when it lands after a jump and when its suspension hits the bump stops. Speed.exe 1.4
// 0x526db0 (when it lands), 0x526b50 (landing), 0x526c70 (bottoming out); docs/module-audio.md.
#include <cstdint>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class SuspensionSounds {
public:
    explicit SuspensionSounds(uint32_t seed) : random_(seed) {}
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    void land(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void bottom_out(const RaceSoundInput& in, std::vector<SoundCommand>& out);

    SoundRandom random_;
    HeldShot landing_{LoopChannel::Landing}, bump_stop_{LoopChannel::BottomOut};
    float in_air_ = 0;     // s
    float impulses_ = -1;  // RaceSoundInput::bottom_out_total of the last frame, -1 before the first
};

}  // namespace nfsu::audio
