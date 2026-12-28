#pragma once
// The sound of a street prop a car runs into, by the kind of prop (class IMPACT_SMOKABLE of IMPACT_MB.abk). Speed.exe
// 1.4: 0x465830 (the contact), 0x5314e0 (is it played), 0x531670 (strength), 0x52f7b0 (sample), 0x52fb60 (voices),
// 0x532440 (the water that runs out of a drum); docs/module-audio.md "Street props".
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {

// In the order of their samples in the bank.
enum class PropSound : uint8_t {
    GarbageBag,
    TrafficCone,
    OilDrum,
    SawHorse,
    ShoppingCart,
    Metal,  // signs, parking meters, everything else
    WoodSign,
    Trashcan,
    WaterDrum,
    WoodBox,
    MetalFence,
};
constexpr int kPropSounds = 11;

// smack_type: name hash of the class (StreetPropClass::smack_type).
PropSound prop_sound(uint32_t smack_type);

// The places a kind of prop has in Bank::Impact.
struct PropSamples {
    int first = 1, count = 1;
};
PropSamples prop_samples(PropSound kind);

// The curves from strength to volume and pitch. nullptr without the file.
std::shared_ptr<const SoundPatch> load_impact_patch(const std::string& path);

class PropHitSounds {
public:
    // patch: load_impact_patch. Without it volume follows the strength in a straight line.
    PropHitSounds(std::shared_ptr<const SoundPatch> patch, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    struct Voice {
        explicit Voice(LoopChannel channel) : sound(channel) {}

        HeldShot sound;
        std::optional<PatchState> state;
        PropHitSound hit;
        float rest = 0;     // s in which it counts as sounding
        float unspent = 0;  // ms the curves have not moved by yet
        float level = 0;    // before the distance, 0..1
    };
    // A car and a prop that touch. Later pushes of the same contact stay silent.
    struct Contact {
        int car = 0, prop = 0;
        float rest = 0;  // s until it is over
    };

    bool begins(const PropHitSound& hit);
    Voice* voice_for(const PropHitSound& hit, const Vec3& ear);
    void play(Voice& voice, const PropHitSound& hit, const RaceSoundInput& in, std::vector<SoundCommand>& out);
    uint8_t next_slot(PropSound kind);
    void spill(const PropHitSound& hit, const RaceSoundInput& in, std::vector<SoundCommand>& out);

    std::shared_ptr<const SoundPatch> patch_;
    SoundRandom random_;
    std::array<Voice, 5> voices_;  // 0x6f7e94
    std::vector<Contact> contacts_;
    std::array<int, kPropSounds> turn_{};
    std::vector<int> spilled_;  // water drums that already had their second sound
};

}  // namespace nfsu::audio
