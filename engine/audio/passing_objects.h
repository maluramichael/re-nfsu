#pragma once
// The short noise of a lamp post or pillar the player's car drives past. The places come from the track
// (assets/sound_spheres.h). Speed.exe 1.4 0x526320 (which one), 0x534df0 (lamp post), 0x535190 (pillar), 0x534c50
// (volume and side while it sounds); docs/module-audio.md. The crossings belong to wind_noise.h.
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/sound_spheres.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class PassingObjects {
public:
    PassingObjects(std::vector<SoundSphere> spheres, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Voice {
        explicit Voice(LoopChannel channel) : sound(channel) {}

        HeldShot sound;
        int sphere = -1;  // the last one it played, which does not start again before another one
        float volume = 0;
    };
    // Two voices take turns, so the last object rings out while the next one starts.
    struct Pair {
        std::array<Voice, 2> voices;
        size_t next = 0;
    };

    void pass(size_t sphere, const RaceSoundInput& in, std::vector<SoundCommand>& out);

    SoundRandom random_;
    std::vector<SoundSphere> spheres_;
    std::vector<bool> inside_;  // per sphere
    Pair lamps_, pillars_;
};

}  // namespace nfsu::audio
