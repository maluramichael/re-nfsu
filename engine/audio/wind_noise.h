#pragma once
// The wind around the player's car: it sounds from a point on the left and one on the right of the car. The faster it
// goes, the closer they are and the further they lie to the side. The program in the bank of the wind blends three
// samples by the speed and lets them swell and fade (sound_patch.h). At a crossing both points let go of the car
// for a moment and stay behind, so the wind sweeps past. Speed.exe 1.4 0x535710 (points), 0x535e90 (crossing), 0x535c90
// (volume); docs/module-audio.md.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/sound_spheres.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {

class WindNoise {
public:
    // spheres: only the crossings are used. rules: the program of the bank (class FX_WIND), silent without it.
    WindNoise(const std::vector<SoundSphere>& spheres, std::shared_ptr<const SoundPatch> rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const;
    bool sweeping() const { return sweeping_; }

private:
    struct Side {
        Side(float to_left, WindParam its_volume, WindParam its_azimuth)
            : sign(to_left), volume(its_volume), azimuth(its_azimuth) {}

        float sign;  // 1 left, -1 right
        WindParam volume, azimuth;
        Vec3 point;      // while it sweeps
        Vec3 drift;      // m/s
        float rest = 0;  // s until it turns back to the car, then until it is there
        bool returning = false;
    };

    void start_sweep(const Vec3& crossing, const RaceSoundInput& in);
    void sweep(const RaceSoundInput& in, float dt);
    void blow(PatchState& rules, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    static void aim(Side& side, const Vec3& to, float speed);

    std::array<Side, 2> sides_{Side(1, WindParam::LeftVolume, WindParam::LeftAzimuth),
                               Side(-1, WindParam::RightVolume, WindParam::RightAzimuth)};
    std::vector<SoundLoop> loops_;  // one per voice of the program
    std::optional<PatchState> rules_;
    std::vector<SoundSphere> crossings_;
    bool sweeping_ = false;
};

}  // namespace nfsu::audio
