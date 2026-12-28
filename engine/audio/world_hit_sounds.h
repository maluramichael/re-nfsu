#pragma once
// The sound of a car that hits a wall or another car (class IMPACT_WORLD of IMPACT_MB.abk). Speed.exe 1.4: 0x465830
// (the contact), 0x531350 (starts the sound), 0x530f80 (strength), 0x531f60 and 0x531d10 (sample), 0x531ff0 (is it
// played); docs/module-audio.md "Hits on walls and cars".
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

class WorldHitSounds {
public:
    // rules: the program of the bank for IMPACT_WORLD, silent without it.
    WorldHitSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Voice {
        explicit Voice(LoopChannel channel) : sound(channel) {}

        HeldShot sound;
        WorldHitSound hit;
        float rest = 0;   // s in which it counts as sounding
        float level = 0;  // before the distance, 0..1
    };
    // Two bodies that touch. Later pushes of the same contact stay silent.
    struct Contact {
        WorldHitSound hit;
        float rest = 0;  // s until it is over
    };
    static constexpr size_t kKinds = 4;  // wall or car, side or not

    bool begins(const WorldHitSound& hit);
    void play(Voice& voice, const WorldHitSound& hit, const RaceSoundInput& in, std::vector<SoundCommand>& out);

    std::shared_ptr<const SoundPatch> rules_;
    SoundRandom random_;
    std::array<Voice, 5> voices_;  // 0x6f7e94
    std::vector<Contact> contacts_;
    std::array<int, kKinds> turn_{};
};

}  // namespace nfsu::audio
