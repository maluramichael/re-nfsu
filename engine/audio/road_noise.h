#pragma once
// Tyres rolling over the road: one loop per side, chosen by the surface under it, and a short sound when a wheel comes
// onto or off a rough surface. Speed.exe 1.4 0x52a890 (loops), 0x52adf0 (transitions); docs/module-audio.md.
#include <array>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// Which of the eight loops of ROADNOISE_00 a surface has, -1 none (0x52cea0).
int road_noise_index(int surface);
// Loudness over speed (m/s), 0..1 (curve 0x705818).
float road_noise_level(float speed);

class RoadNoise {
public:
    explicit RoadNoise(uint32_t seed) : random_(seed) {}
    void update(const RaceSoundInput& in, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Side {
        SoundLoop loop;
        float pan = 0;
        int surface = -1;  // last one under a wheel that touched the ground
    };
    int transition(int from, int to);
    static void roll(Side& side, int index, const RaceSoundInput& in, std::vector<SoundCommand>& out);

    SoundRandom random_;
    std::array<Side, 2> sides_{Side{SoundLoop(LoopChannel::RoadLeft), -0.5f, -1},
                               Side{SoundLoop(LoopChannel::RoadRight), 0.5f, -1}};
};

}  // namespace nfsu::audio
