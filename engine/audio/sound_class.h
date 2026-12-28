#pragma once
// The classes of sounds the mixer of the original tells apart (Speed.exe 1.4 US, 0x536c20). race_mix.h sets the level
// of each one by what happens in the race.
#include <cstdint>

namespace nfsu::audio {

enum class SoundClass : uint8_t {
    Unmixed,       // class 0: menu, movies, speech
    Engine,        // 1: the player's engine, exhaust, its pops and its reflection in a tunnel
    Nitrous,       // 2
    Turbo,         // 3
    Tyres,         // 4
    Shifting,      // 5
    Wind,          // 6
    Hits,          // 7: walls, cars, street props, scraping, landing, bottoming out
    Road,          // 8
    Surroundings,  // 9: traffic, horns, lamp posts, pillars, mouths of tunnels
    Opponents,     // 10: their engines
    Music,         // stream 1
    City,          // stream 2: background of the part of the city
    CityNoise,     // stream 3: single noises at a place
};
constexpr int kSoundClasses = 14;

}  // namespace nfsu::audio
