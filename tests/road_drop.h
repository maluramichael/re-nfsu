#pragma once
// The body of the player's car on the road of a real track, for the sounds of it.
#include <cmath>
#include <string>
#include <vector>

#include "../app/hit_sound_input.h"
#include "audio/scrape_sounds.h"
#include "game/race_simulation.h"

namespace nfsu::test {

struct RoadDrop {
    float up = 1;         // 1: on its wheels, -1: upside down
    float nose_down = 0;  // sine
};

struct RoadDropResult {
    std::vector<audio::WorldHitSound> hits;
    std::vector<audio::SoundCommand> scrape;
};

// The car falls 2 m at 20 m/s ahead and 10 m/s down, on the straight after the start of track 1001. 2 s.
inline RoadDropResult road_drop(const std::string& game_dir, RoadDrop drop, audio::ScrapeSounds* scrape = nullptr) {
    constexpr float kDt = 1.0f / 60.0f;
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    RaceSimulation sim(game_dir, setup);
    while (sim.race().state() != RaceState::Running) sim.update(kDt);
    sim.take_body_contacts();

    Vehicle& car = *sim.racer(0).vehicle;
    const Vec3 ahead = normalize({car.forward().x, car.forward().y, 0});
    const Vec3 left = normalize({car.left().x, car.left().y, 0});
    VehicleMotion motion = car.motion();
    motion.position = motion.position + Vec3{0, 0, 2};
    motion.forward = ahead * std::sqrt(1 - drop.nose_down * drop.nose_down) - Vec3{0, 0, drop.nose_down};
    motion.left = left * drop.up;
    motion.velocity = ahead * 20 - Vec3{0, 0, 10};
    car.set_motion(motion);

    RoadDropResult out;
    for (int i = 0; i < 120; ++i) {
        sim.update(kDt);
        audio::RaceSoundInput in;
        in.ear = car.position();
        app::fill_world_hits(in, sim, sim.take_body_contacts());
        out.hits.insert(out.hits.end(), in.world_hits.begin(), in.world_hits.end());
        if (scrape) scrape->update(in, kDt, out.scrape);
    }
    return out;
}

}  // namespace nfsu::test
