#pragma once
// The sound of a car that scrapes along a wall or on the road (class SCRAPE_WORLD of SCRAPE_MB.abk). Two cars that rub
// against each other and street props have none in the original either. Speed.exe 1.4: 0x531080 (starts the sound),
// 0x531030 (strength), 0x530e80 (each frame), 0x5307e0 (end); docs/module-audio/impacts-and-wind.md "Scraping along
// walls and on the road".
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class ScrapeSounds {
public:
    // rules: the program of the bank for SCRAPE_WORLD, silent without it.
    ScrapeSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Voice {
        explicit Voice(LoopChannel channel) : loop(channel) {}

        SoundLoop loop;
        WorldHitSound hit;  // the last push of its contact
        float rest = 0;     // s until it is silent if no push follows
        std::optional<PatchState> rules;
    };

    void push(const WorldHitSound& hit, const RaceSoundInput& in);
    static void sound(Voice& voice, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);

    std::shared_ptr<const SoundPatch> rules_;
    SoundRandom random_;
    std::array<Voice, 5> voices_;
};

}  // namespace nfsu::audio
