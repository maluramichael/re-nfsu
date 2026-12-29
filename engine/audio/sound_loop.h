#pragma once
// Voices of the race sounds that a class steers while they play, as commands.
// SoundLoop: one voice as commands for SfxPlayer, looped unless its tone says once: starts when it becomes audible,
// starts anew when the sample changes and ends at silence. The caller owns the volume curve.
#include <optional>
#include <vector>

#include "audio/sound_commands.h"

namespace nfsu::audio {

struct LoopTone {
    SampleRef sample;
    float volume = 0;
    float pitch = 1;
    float pan = 0;
    std::optional<SoundClass> sound_class = std::nullopt;  // as in SoundCommand
    bool once = false;                                     // a sample without a loop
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

// One sample that is played once and can still be moved and turned down while it sounds. A new one replaces it.
class HeldShot {
public:
    explicit HeldShot(LoopChannel channel) : channel_(channel) {}

    void play(const LoopTone& tone, std::vector<SoundCommand>& out);
    void set(float volume, float pan, float dt, std::vector<SoundCommand>& out);
    void hold(float dt, std::vector<SoundCommand>& out) { set(tone_.volume, tone_.pan, dt, out); }
    // Pause: silent, but the sample runs on.
    void mute(std::vector<SoundCommand>& out) const;

private:
    LoopChannel channel_;
    LoopTone tone_;
    float rest_ = 0;  // s in which it may still sound
};

}  // namespace nfsu::audio
