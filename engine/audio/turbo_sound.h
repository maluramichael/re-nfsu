#pragma once
// The turbocharger of the player's car: its boost pressure and the two sounds made from it, the whistle while it
// spools up and the blow-off when the throttle closes. The program in the bank (class FX_TURBO_01, sound_patch.h) makes
// sample, volume and pitch of them. Speed.exe 1.4 0x46ccc0 (pressure), 0x528830 (whistle), 0x528b60 and 0x528470
// (blow-off); docs/module-audio.md.
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "assets/car_parts.h"
#include "audio/hearing.h"
#include "audio/sound_commands.h"
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"
#include "audio/sound_random.h"

namespace nfsu::audio {

// Boost pressure. A quantity of the sound only: the engine power has the turbo in its torque curve.
class TurboBoost {
public:
    // peak: highest value of the turbo curve of the engine, 0 = no turbo.
    explicit TurboBoost(float peak);
    // rpm_share: 0 idle .. 1 highest engine speed.
    void update(float throttle, float rpm_share, float dt);
    // -0.33 .. 1.32, the pressure in the unit of the sound (car+0x1278).
    float value() const { return max_ > 0 ? boost_ / max_ * kFullValue : 0.0f; }

    static constexpr float kFullValue = 1 / (4 * 0.19f);

private:
    enum class State { Idle, Building, Release };
    void release(float dt);

    float max_;
    float boost_ = 0;
    State state_ = State::Idle;
    float from_ = 0;     // pressure when the throttle closed
    double time_ = 0;    // seconds since then
    float extreme_ = 0;  // last turning point of the swinging pressure, 0 = none yet
};

struct TurboSetup {
    TurboSoundInfo info;
    float peak = 0;  // highest value of the turbo curve of the engine, 0 = no turbo
    EngineSideRule side;
};

class TurboSound {
public:
    // rules: the program of the bank (class FX_TURBO_01), silent without it.
    TurboSound(const TurboSetup& setup, std::shared_ptr<const SoundPatch> rules, uint32_t seed);
    void update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out);
    void mute(std::vector<SoundCommand>& out) const { whistle_.mute(out); }

private:
    enum class State { Off, Spooling, BlowOff };
    void step(const RaceSoundInput& in, std::vector<SoundCommand>& out);
    void spool(float rpm);
    void blow_off(const RaceSoundInput& in, std::vector<SoundCommand>& out);
    // Tells a program everything but the kind. volume: 0..0x7fff at the car, pressure: 1024 = full.
    void tell(PatchState& rules, const RaceSoundInput& in, float volume, int pressure) const;
    float whistle_volume() const;
    float drop() const { return (drops_[0] + drops_[1] + drops_[2]) / 3; }

    TurboSoundInfo info_;
    EngineSideRule side_;
    std::shared_ptr<const SoundPatch> rules_;
    std::optional<PatchState> whistle_rules_;  // empty without a turbo or without the program
    TurboBoost boost_;
    SoundRandom random_;
    SoundLoop whistle_{LoopChannel::Turbo};
    State state_ = State::Off;
    float spooled_ = 0;             // 0..info_.full
    std::array<float, 3> drops_{};  // fall of the pressure in the last three frames
    size_t drop_next_ = 0;
    std::optional<PatchState> blow_off_;  // sounds in state BlowOff
    bool full_ = false;                   // at its limit: after a second the whistle gets quieter
    float full_for_ = 0;                  // seconds
    float rest_ = 0;                      // time not yet stepped
};

}  // namespace nfsu::audio
