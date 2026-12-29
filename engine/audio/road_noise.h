#pragma once
// Tyres rolling over the road: a loop per side, chosen by the surface under it, and a short sound when a side comes
// onto or off a rough surface. Volume and pitch follow speed, slip and grip, the programs of the bank do the rest.
// Speed.exe 1.4 0x52a890 (loops), 0x52adf0 (transitions), 0x52d8b0 (volume and pitch); docs/module-audio.md.
#include <array>
#include <memory>
#include <optional>
#include <vector>

#include "audio/car_side.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// Which of the eight loops of ROADNOISE_00 a surface has, -1 none (0x52cea0).
int road_noise_index(int surface);
// Loudness over speed (m/s), 0..1 (curve 0x705818).
float road_noise_level(float speed);

// The two programs of ROADNOISE_00. The game hands each call to both, and the one that is not meant by
// RoadParam::Mode ends at once; here each call goes to the right one.
struct RoadRules {
    std::shared_ptr<const SoundPatch> single;  // places 1 to 4
    std::shared_ptr<const SoundPatch> loops;   // places 5 to 12, on dirt also 13 to 16
};

class RoadNoise {
public:
    // Silent without its programs.
    RoadNoise(RoadRules rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;

private:
    static constexpr size_t kVoices = 3;  // the road and two that take turns with the stones of a dirt road

    // One loop from its start until it has faded out.
    struct Roll {
        std::optional<PatchState> state;
        std::vector<SoundLoop> voices;
    };
    struct Side {
        bool left = false;
        int surface = -1;  // the last one both wheels agreed on
        int index = -1;    // loop of that surface
        std::array<Roll, 2> rolls;
        size_t current = 0;  // the other one fades out
    };

    void change_surface(Side& side, int surface);
    int transition(int from, int to);
    void edge(int index, const RaceSoundInput& in, int azimuth, std::vector<SoundCommand>& out) const;
    static void steer(Side& side, const SideWheels& wheels, const RaceSoundInput& in, int azimuth);
    static void play(Roll& roll, float dt, std::vector<SoundCommand>& out);

    RoadRules rules_;
    SoundRandom random_;
    std::array<Side, 2> sides_;
};

}  // namespace nfsu::audio
