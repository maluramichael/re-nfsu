#pragma once
// What the player hears of the traffic: the rush of a car they pass closely, and the horn of one that comes towards
// them. Speed.exe 1.4 0x525480 and 0x5251e0; docs/module-audio.md.
#include <cstddef>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class TrafficSounds {
public:
    explicit TrafficSounds(uint32_t seed) : random_(seed) {}
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const { horn_.mute(out); }

private:
    struct Car {
        float quiet_until = 0;  // no second rush of the same car before
        float next_horn = 0;    // when it may think about its horn again
    };
    void rush(size_t i, const RaceSoundInput& in, std::vector<SoundCommand>& out);
    void consider_horn(size_t i, const RaceSoundInput& in);
    void sound_horn(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);

    SoundRandom random_;
    SoundLoop horn_{LoopChannel::Horn};
    std::vector<Car> cars_;
    float clock_ = 0;
    size_t horn_car_ = 0;
    uint8_t horn_slot_ = 0;
    float horn_for_ = 0;       // rest of the horn, 0 = silent
    float last_horn_ = -1e9f;  // when any horn started
    float horn_distance_ = -1;
};

}  // namespace nfsu::audio
