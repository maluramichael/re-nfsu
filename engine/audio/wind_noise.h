#pragma once
// The wind around the player's car: two loops that sound from a point on the left and one on the right of the car. The
// faster it goes, the closer they are and the further they lie to the side. At a crossing both points let go of the car
// for a moment and stay behind, so the wind sweeps past. Speed.exe 1.4 0x535710 (points), 0x535e90 (crossing), 0x535c90
// (volume); docs/module-audio.md.
#include <array>
#include <vector>

#include "assets/sound_spheres.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"

namespace nfsu::audio {

class WindNoise {
public:
    // spheres: only the crossings are used.
    explicit WindNoise(const std::vector<SoundSphere>& spheres);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;
    bool sweeping() const { return sweeping_; }

private:
    struct Side {
        Side(LoopChannel channel, float to_left) : loop(channel), sign(to_left) {}

        SoundLoop loop;
        float sign;      // 1 left, -1 right
        Vec3 point;      // while it sweeps
        Vec3 drift;      // m/s
        float rest = 0;  // s until it turns back to the car, then until it is there
        bool returning = false;
    };

    void start_sweep(const Vec3& crossing, const RaceSoundInput& in);
    void sweep(const RaceSoundInput& in, float dt);
    static void aim(Side& side, const Vec3& to, float speed);

    std::array<Side, 2> sides_{Side(LoopChannel::WindLeft, 1), Side(LoopChannel::WindRight, -1)};
    std::vector<SoundSphere> crossings_;
    bool sweeping_ = false;
};

}  // namespace nfsu::audio
