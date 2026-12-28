#pragma once
// The rush of air when the car enters or leaves a tunnel at speed. Speed.exe 1.4 0x52b760 (in), 0x52b8c0 (out),
// 0x52bb90 (when), 0x52ba50 (volume); docs/module-audio.md.
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"

namespace nfsu::audio {

class TunnelRush {
public:
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const { air_.mute(out); }

private:
    HeldShot air_{LoopChannel::Tunnel};
    bool inside_ = false;
    bool rushes_ = false;  // the tunnel entered last
};

}  // namespace nfsu::audio
