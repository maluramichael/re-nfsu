#pragma once
// Before the start the computer's drivers play with the throttle: their engines rev up and fall back until shortly
// before GO. Speed.exe 1.4, 0x524240. The pattern is our own, docs/module-audio/driving.md "Revs before the start".
#include <cstdint>

#include "audio/engine_sound.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// One car. Only the sound: the car itself keeps idling, and the random numbers are not those of the simulation.
class StartRevs {
public:
    explicit StartRevs(uint32_t seed);

    // Moves on by dt. car: what the engine really does. until_go: seconds. Returns what is to be heard.
    EngineDrive update(const EngineDrive& car, float until_go, float dt);
    bool over() const { return phase_ == Phase::Over; }

private:
    enum class Phase { Resting, Rising, Falling, Settling, Over };

    void begin_swell();
    void open_throttle();
    void close_throttle();
    void rest();
    void settle(const EngineDrive& car, float dt);

    SoundRandom random_;
    Phase phase_ = Phase::Resting;
    float elapsed_ = 0;  // s
    float pause_ = 0;    // s left at idle
    int blips_ = 0;      // still to come in this swell, with the one that runs
    int full_blip_ = 0;  // the one that goes to the top, counted like blips_
    float target_ = 0;   // engine speed the needle moves to
    float rpm_ = 0;      // 0..10000 like EngineDrive
    float load_ = 0;     // 0..100
};

}  // namespace nfsu::audio
