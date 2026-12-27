#pragma once
// One looped voice as commands for SfxPlayer: starts when it becomes audible, starts anew when the sample changes and
// ends at silence. The caller owns the volume curve.
#include <vector>

#include "audio/sound_commands.h"

namespace nfsu::audio {

struct LoopTone {
    SampleRef sample;
    float volume = 0;
    float pitch = 1;
    float pan = 0;
};

class SoundLoop {
public:
    explicit SoundLoop(LoopChannel channel) : channel_(channel) {}

    void set(const LoopTone& tone, std::vector<SoundCommand>& out);
    // Pause: silent, but the loop runs on.
    void mute(std::vector<SoundCommand>& out) const;
    bool on() const { return on_; }

private:
    LoopChannel channel_;
    SampleRef sample_;
    bool on_ = false;
};

}  // namespace nfsu::audio
