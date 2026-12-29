#pragma once
// The tyres of the player's car: both sides sound on their own. From wheelspin, grip, slide and braking come three
// strengths per side, and the program in the bank of the tyres (class FX_SKID, sound_patch.h) makes samples, volumes
// and pitches of them. Speed.exe 1.4: 0x52dc70 (wheels), 0x52d010 (strengths), 0x527ca0 (what the program is told);
// docs/module-audio.md.
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "audio/car_side.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {

// Mean of the last frames.
class SkidAverage {
public:
    float add(float value);

private:
    std::array<float, 5> last_{};  // 0x52c9c4
    size_t next_ = 0, count_ = 0;
};

// What the program of the tyres is told about one side.
struct SkidStrength {
    int spin = 0;   // 0..1024, driven wheels that turn too fast
    int slide = 0;  // 0..1024, the car drives sideways
    int brake = 0;  // 0..1023, held wheels
};

struct TyreSetup {
    int level = 0;       // tyre upgrade 0..3
    bool drift = false;  // drift race
};

class TyreSounds {
public:
    // rules: the program of the bank (class FX_SKID), silent without it.
    TyreSounds(TyreSetup setup, const std::shared_ptr<const SoundPatch>& rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

    const SkidStrength& left() const { return sides_[0].strength; }
    const SkidStrength& right() const { return sides_[1].strength; }

private:
    struct Side {
        bool left = false;
        SkidStrength strength;
        SkidAverage spin, brake;
        int gripless_frames = 0;
        int skid = 0;              // how far its tyres are beyond their limit, 0..1024
        int slide = 0, crawl = 0;  // follow their value step by step
        int surface = 0;           // under both wheels, the last one they agreed on
        std::optional<PatchState> rules;
        std::vector<SoundLoop> loops;  // one per voice of the program
    };
    struct Way;

    void step(const RaceSoundInput& in);
    // How far the tyres are beyond their limit, 0..1024.
    int skid(Side& side, const SideWheels& wheels, float speed) const;
    void slide(Side& side, const Way& way) const;
    void brake(Side& side, const Way& way, const SideWheels& wheels, bool braking) const;
    static void sound(Side& side, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);

    std::array<Side, 2> sides_;
    bool good_tyres_, drift_;
    double rest_ = 0;  // s not yet stepped
};

}  // namespace nfsu::audio
