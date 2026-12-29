#pragma once
// The classes of sounds the mixer of the original tells apart (Speed.exe 1.4 US, 0x536c20). race_mix.h sets the level
// of each one by what happens in the race.
#include <cstdint>

namespace nfsu::audio {

enum class SoundClass : uint8_t {
    Unmixed,         // class 0: menu, movies, speech
    Engine,          // 1: the player's engine, exhaust, its pops and its reflection in a tunnel
    Nitrous,         // 2
    Turbo,           // 3
    Tyres,           // 4
    Shifting,        // 5
    Wind,            // 6
    Hits,            // 7: scraping, landing, bottoming out, water of the drum
    Road,            // 8: the wheels roll
    Surroundings,    // 9: horns, mouths of tunnels
    Opponents,       // 10: their engines
    Music,           // stream 1
    City,            // stream 2: background of the part of the city
    CityNoise,       // stream 3: single noises at a place
    SpecialStreams,  // stream 4: a blown engine, a totaled car, the train, the plane
    // The same levels as Hits, Road and Surroundings, but the slider of the music acts on them in another way.
    Impacts,    // 7: a wall, a car or a street prop is hit
    RoadEdges,  // 8: the wheels roll onto or off a rough surface
    Passing,    // 9: rush of a traffic car, lamp posts, pillars
};
constexpr int kSoundClasses = 18;

}  // namespace nfsu::audio
