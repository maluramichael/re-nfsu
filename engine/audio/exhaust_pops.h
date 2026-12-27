#pragma once
// Pops from the exhaust of the player's car when the throttle is closed at high engine speed. Speed.exe 1.4 0x527480;
// docs/module-audio.md.
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class ExhaustPops {
public:
    // engine_level: engine upgrade 0..3
    ExhaustPops(int engine_level, uint32_t seed) : loud_(engine_level >= 1), random_(seed) {}
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);

private:
    void pop(float rpm, std::vector<SoundCommand>& out);

    bool loud_;
    SoundRandom random_;
    bool waiting_ = false;
    float wait_ = 0;  // seconds until the next one
    int next_ = 0;    // the samples take turns
};

}  // namespace nfsu::audio
