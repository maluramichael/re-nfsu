#pragma once
// How loud each class of sounds is at the moment. The original has a table of states, each with a level per class; the
// state with the highest priority holds, and the levels fade from one to the next (Speed.exe 1.4 US: table 0x743c98,
// filled by 0x536df0; enter 0x5368b0, leave 0x536a70). docs/module-audio.md, "Levels per class and race state".
#include <array>
#include <cstdint>

#include "audio/glide.h"
#include "audio/mixer.h"
#include "audio/sound_class.h"
#include "audio/sound_commands.h"

namespace nfsu::audio {

// In the order of the original's table: its states 1 to 5, 7, 10 and 11.
enum class MixState : uint8_t { Drift, Drag, Road, Tunnel, Nitrous, SpecialCamera, HighSpeed, Standing };
constexpr int kMixStates = 8;

class RaceMix {
public:
    // race: Drift, Drag or Road, the state that holds while nothing else happens.
    explicit RaceMix(MixState race = MixState::Road);

    // Slider of the music, 0..1. The louder the music, the quieter wind, road and city, and the louder hits and what
    // the car passes (0x5365e0). Drift and drag ignore it.
    void set_music_slider(float slider) { music_slider_ = slider; }
    void update(const RaceSoundInput& in, float dt);
    MixState state() const { return state_; }
    // 0..1
    float level(SoundClass c) const { return levels_[static_cast<size_t>(c)].value() * slider_share(c); }
    void apply(Mixer& mixer) const;

private:
    bool rushing(const RaceSoundInput& in, float dt);
    bool standing(const RaceSoundInput& in, float dt);
    float slider_share(SoundClass c) const;
    void enter(MixState state);
    void leave(MixState state);
    void fade_to(MixState state, int ms);

    MixState race_, state_;
    float music_slider_ = 0;
    std::array<bool, kMixStates> entered_{};
    std::array<Glide, kSoundClasses> levels_{};
    bool tunnel_ = false, nitrous_ = false;
    int gear_ = 0;
    double in_gear_ = 0;  // s since the last gear change
    double slow_ = 0;     // s below the speed of a standing car
};

}  // namespace nfsu::audio
