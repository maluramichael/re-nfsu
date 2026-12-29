#include "audio/turbo_sound.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#include "audio/voice_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kStep = 1.0f / 60.0f;  // the original steps once per frame

// Pressure (0x46ccc0).
constexpr float kPeakShare = 0.19f;                                     // 0x6b7218
constexpr float kIdleShare = 0.25f;                                     // 0x6b721c
constexpr float kThrottleOn = 0.3f;                                     // 0x6b7220
constexpr float kBuildRate = 2;                                         // 0x6b7224
constexpr float kSwingEnd = 0.15f, kReleaseSeconds = 0.5f;              // 0x6b7228, 0x6b722c
constexpr float kSwing = 0.015f, kSwingRate = 6.5f, kSwingFrom = 1.1f;  // 0x6b7230, 0x6b7234, 0x6ccc20

// Sound (0x528830, 0x528b60, 0x528470).
constexpr float kSpooling = 0.01f, kSpoolDown = 0.5f;  // 0x6cc79c, 0x6b65dc, per frame
constexpr float kSpoolIdleRpm = 1000, kSpoolRpmRange = 100, kSpoolIdleShare = 0.4f;
constexpr float kLoadOn = 20;                                     // 0x6f80ec
constexpr float kBlowOffDrop = 0.2f;                              // 0x6cc960
constexpr float kHardBlowOff = 0.75f;                             // 0x6cca08
constexpr float kFullHold = 1, kSettleSeconds = 2;                // 0x5289cd
constexpr float kSettleAngle = 0.6f * 1.57079633f;                // 0x6b65d4, cosine table 0x6f7220
constexpr float kBlowOffSeconds = 1.0f;                           // own value, the original waits for the sample
constexpr int kWhistleKind = 0, kBlowOffKind = 1, kHardKind = 2;  // the program picks one of the hard samples
constexpr float kFullPressure = 1024;                             // 0x6cc8e0
constexpr int kBlowOffPressure = 0xfff;                           // 0x528c07
constexpr SoundReaches kReaches{{1, 25}, {1, 15}, {1, 25}};       // m, 0x6f42d0

}  // namespace

TurboBoost::TurboBoost(float peak) : max_(peak / kPeakShare) {}

void TurboBoost::update(float throttle, float rpm_share, float dt) {
    if (max_ <= 0 || dt <= 0) return;
    const bool open = throttle >= kThrottleOn;
    switch (state_) {
        case State::Idle:
            if (open)
                state_ = State::Building;
            else
                boost_ = -kIdleShare * max_ * (std::min)(1.0f, 2 * rpm_share);
            break;
        case State::Building:
            if (open) {
                boost_ = (std::min)(max_, boost_ + rpm_share * kBuildRate * (std::min)(1.0f, throttle) * dt);
                break;
            }
            state_ = State::Release;
            from_ = boost_;
            time_ = dt;
            extreme_ = 0;
            break;
        case State::Release:
            release(dt);
            break;
    }
}

// The pressure swings down to the idle value, ever faster and with less and less width.
void TurboBoost::release(float dt) {
    const float idle = -kIdleShare * max_;
    const float swing = std::cos(kSwingRate * std::pow(static_cast<float>(time_) + kSwingFrom, 4.0f));
    const float width = from_ / max_ / static_cast<float>(time_) * kSwing;
    const float value = (std::max)(2 * idle, (std::min)(from_, swing * width + idle));
    bool settled = false;
    if (extreme_ == 0) {
        extreme_ = value;
    } else if ((value > boost_ && boost_ < extreme_) || (value < boost_ && boost_ > extreme_)) {
        settled = std::fabs(boost_ - extreme_) < kSwingEnd;
        extreme_ = boost_;
    }
    boost_ = value;
    time_ += dt;
    if (settled || time_ > kReleaseSeconds) state_ = State::Idle;
}

TurboSound::TurboSound(const TurboSetup& setup, std::shared_ptr<const SoundPatch> rules, uint32_t seed)
    : info_(setup.info), side_(setup.side), rules_(std::move(rules)), boost_(setup.peak), random_(seed) {
    if (!rules_ || setup.peak <= 0 || info_.full <= 0) return;
    whistle_rules_.emplace(rules_, seed);
    whistle_rules_->set(TurboParam::Kind, kWhistleKind);
}

void TurboSound::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (!whistle_rules_) return;
    rest_ += dt;
    const int steps = static_cast<int>(rest_ / kStep);
    rest_ -= static_cast<float>(steps) * kStep;
    for (int k = 0; k < steps; ++k) step(in, out);
    tell(*whistle_rules_, in, whistle_volume(), static_cast<int>(spooled_ / info_.full * kFullPressure));
    whistle_rules_->advance(dt);
    whistle_.set(voice_tone(whistle_rules_->voices().front(), Bank::Turbo), out);
}

float TurboSound::whistle_volume() const {
    const float volume = spooled_ / info_.full * static_cast<float>(info_.spool_volume);
    if (!full_) return volume;
    return volume * std::cos(kSettleAngle * std::clamp((full_for_ - kFullHold) / kSettleSeconds, 0.0f, 1.0f));
}

void TurboSound::tell(PatchState& rules, const RaceSoundInput& in, float volume, int pressure) const {
    const float heard = heard_from(kReaches, in.ear, in.look, in.position).volume;  // 0x5283f0
    rules.set(TurboParam::Volume, std::clamp(static_cast<int>(volume * heard), 0, kPatchFullVolume));
    rules.set(TurboParam::Pressure, pressure);
    rules.set(TurboParam::Azimuth, patch_azimuth(heard_angle(in.ear, in.look, in.position)));
    rules.set(TurboParam::EngineSide, engine_side(side_, {in.hood, in.ear, in.position, in.forward}));
    rules.set(TurboParam::EngineRpm, static_cast<int>(in.rpm));
}

void TurboSound::step(const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    const float before = boost_.value();
    boost_.update(in.shifting ? 0.0f : in.throttle, in.rpm_share, kStep);
    drops_[drop_next_] = before - boost_.value();
    drop_next_ = (drop_next_ + 1) % drops_.size();
    spool(in.rpm);
    switch (state_) {
        case State::Off:
            if (in.load > kLoadOn) state_ = State::Spooling;
            break;
        case State::Spooling:
            if (drop() <= kBlowOffDrop) break;
            blow_off(in, out);
            break;
        case State::BlowOff:
            blow_off_for_ -= kStep;
            if (blow_off_for_ <= 0) state_ = State::Off;
            break;
    }
}

void TurboSound::spool(float rpm) {
    spooled_ += boost_.value() > kSpooling ? boost_.value() : -kSpoolDown;
    const float turning = std::clamp((rpm - kSpoolIdleRpm) / kSpoolRpmRange, 0.0f, 1.0f);
    const float limit = info_.full * (kSpoolIdleShare + (1 - kSpoolIdleShare) * turning);
    spooled_ = std::clamp(spooled_, 0.0f, limit);
    full_for_ = full_ ? full_for_ + kStep : 0;
    full_ = spooled_ >= limit;
}

void TurboSound::blow_off(const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    const float share = spooled_ / info_.full;
    // A wide seed: the first number after a small one is always even or always odd, and it chooses the sample.
    PatchState rules(rules_, static_cast<uint32_t>(random_.below((std::numeric_limits<int>::max)())));
    rules.set(TurboParam::Kind, share > kHardBlowOff ? kHardKind : kBlowOffKind);
    tell(rules, in, share * static_cast<float>(info_.blow_off_volume), kBlowOffPressure);
    rules.tick(kPatchTickMs);
    const LoopTone tone = voice_tone(rules.voices().front(), Bank::Turbo);
    if (tone.volume > 0) out.push_back({SoundOp::Shot, LoopChannel{}, tone.sample, tone.volume, tone.pitch, tone.pan});
    state_ = State::BlowOff;
    blow_off_for_ = kBlowOffSeconds;
    spooled_ = 0;
    full_ = false;
}

}  // namespace nfsu::audio
