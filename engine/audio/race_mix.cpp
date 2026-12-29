#include "audio/race_mix.h"

#include <cmath>
#include <cstddef>

#include "audio/hearing.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {
namespace {

constexpr float kFullLevel = static_cast<float>(kPatchFullVolume);
constexpr float kDefaultLevel = 0x3fe6;  // where a state names none, 0x536d00

// The classes a state names a level for: Engine to Surroundings, then the streams Music to SpecialStreams.
constexpr size_t kNamedClasses = 9, kNamedStreams = 4;

struct StateLevels {
    int priority;            // +0x00
    int enter_ms, leave_ms;  // +0x04, +0x08
    std::array<float, kNamedClasses> classes;
    std::array<float, kNamedStreams> streams;
};

// Only the states and classes that sound here, from 0x743c98 (0x6c bytes per state; classes from +0x0c, stream
// 0 at +0x38, Music at +0x3c).
constexpr std::array<StateLevels, kMixStates> kStates{{
    {1, 1500, 1500, {13500, 9000, 7000, 30500, 23000, 5000, 32767, 22000, 10000}, {26500, 16000, 12000, 12000}},
    {1, 1500, 1500, {21000, 15000, 15000, 26000, 32500, 32000, 29500, 29500, 31500}, {1000, 5000, 6000, 32767}},
    {1, 1500, 1500, {18000, 16000, 10000, 24500, 21500, 23000, 26500, 24500, 32500}, {32767, 16000, 14000, 32500}},
    {5, 100, 300, {22500, 22000, 12500, 28500, 18000, 10000, 28500, 20000, 28000}, {32767, 10000, 14000, 31500}},
    {10, 0, 500, {16000, 32767, 13000, 12000, 28500, 32500, 20500, 16000, 29500}, {32767, 10000, 10000, 31500}},
    {50, 0, 200, {22000, 9000, 5000, 20000, 8000, 30500, 28500, 24000, 28000}, {32767, 14000, 16000, 31500}},
    {11, 5000, 500, {14500, 28500, 8000, 18000, 14000, 32767, 28500, 32500, 31000}, {32767, 6000, 20000, 32500}},
    {2, 3000, 3000, {9500, 9000, 7000, 16000, 15000, 13000, 18500, 19500, 24000}, {32767, 20000, 20000, 32500}},
}};

// High speed, 0x52c200.
constexpr float kRushingRpm = 6000;       // of 10000, 0x6ccbfc
constexpr int kRushingGear = 6;           // as EngineDrive::gear: fifth gear
constexpr float kRushingMph = 150;        // 0x6ccbf8
constexpr double kRushingAfterShift = 6;  // s, 0x6b65cc

// A standing car, 0x52c288 to 0x52c33d.
constexpr float kStandingMph = 6;        // 0x6cc7a8
constexpr double kStandingAfter = 3;     // s, 0x6cc7ac
constexpr double kStandingRaceTime = 3;  // s, 0x6cc7ac

// Slider of the music, 0x5365e0. The original takes the sine from a table of 512 steps (0x6f7a1c).
constexpr float kHalfPi = 1.57079633f;
constexpr float kFrontQuietest = 22000, kFrontRange = 10767;  // out of 0x7fff

const StateLevels& levels_of(MixState state) {
    return kStates[static_cast<size_t>(state)];
}

// The class whose levels the table names.
SoundClass table_class(SoundClass c) {
    if (c == SoundClass::Impacts) return SoundClass::Hits;
    if (c == SoundClass::RoadEdges) return SoundClass::Road;
    return c == SoundClass::Passing ? SoundClass::Surroundings : c;
}

float level_in(MixState state, SoundClass sound) {
    const SoundClass c = table_class(sound);
    if (c == SoundClass::Unmixed) return 1;
    if (c == SoundClass::Opponents) return kDefaultLevel / kFullLevel;
    const StateLevels& levels = levels_of(state);
    if (c >= SoundClass::Music)
        return levels.streams[static_cast<size_t>(c) - static_cast<size_t>(SoundClass::Music)] / kFullLevel;
    return levels.classes[static_cast<size_t>(c) - static_cast<size_t>(SoundClass::Engine)] / kFullLevel;
}

}  // namespace

RaceMix::RaceMix(MixState race) : race_(race), state_(race) {
    entered_[static_cast<size_t>(race)] = true;
    for (size_t c = 0; c < levels_.size(); ++c) {
        const float level = level_in(race, static_cast<SoundClass>(c));
        levels_[c].start(level, level, 0);
    }
}

void RaceMix::update(const RaceSoundInput& in, float dt) {
    if (in.paused) return;
    // Tunnel and nitrous ask once, when they begin (0x52b752, 0x5279b6). The others ask in every frame, in this order
    // (0x52c26c, 0x52c33d, 0x52c38f).
    if (in.tunnel.inside != tunnel_) in.tunnel.inside ? enter(MixState::Tunnel) : leave(MixState::Tunnel);
    tunnel_ = in.tunnel.inside;
    if (in.nitrous != nitrous_) in.nitrous ? enter(MixState::Nitrous) : leave(MixState::Nitrous);
    nitrous_ = in.nitrous;
    rushing(in, dt) ? enter(MixState::HighSpeed) : leave(MixState::HighSpeed);
    standing(in, dt) ? enter(MixState::Standing) : leave(MixState::Standing);
    in.special_camera ? enter(MixState::SpecialCamera) : leave(MixState::SpecialCamera);
    for (Glide& level : levels_) level.step(dt);
}

bool RaceMix::rushing(const RaceSoundInput& in, float dt) {
    in_gear_ = in.gear == gear_ ? in_gear_ + dt : 0;
    gear_ = in.gear;
    return in_gear_ > kRushingAfterShift && in.rpm > kRushingRpm && in.gear >= kRushingGear &&
           in.speed * kMphPerMs > kRushingMph;
}

bool RaceMix::standing(const RaceSoundInput& in, float dt) {
    slow_ = in.speed * kMphPerMs < kStandingMph ? slow_ + dt : 0;
    return slow_ > kStandingAfter && in.race_time > kStandingRaceTime;
}

float RaceMix::slider_share(SoundClass c) const {
    const float slider = race_ == MixState::Road ? music_slider_ : 0;
    switch (c) {
        case SoundClass::Wind:       // 0x535d59
        case SoundClass::Road:       // 0x52ab1f, 0x52ac80
        case SoundClass::City:       // 0x53bc16
        case SoundClass::CityNoise:  // 0x53a799
            return 1 - std::sin(slider * kHalfPi);
        case SoundClass::Impacts:  // 0x53138e
        case SoundClass::Passing:  // 0x52558c, 0x534ce5
            return (kFrontQuietest + kFrontRange * slider) / kFullLevel;
        default:
            return 1;
    }
}

// A state that comes while a more important one holds is dropped, not kept for later: nitrous that burns at the mouth
// of a tunnel leaves the tunnel without its levels.
void RaceMix::enter(MixState state) {
    if (state == state_ || levels_of(state).priority < levels_of(state_).priority) return;
    entered_[static_cast<size_t>(state)] = true;
    fade_to(state, levels_of(state).enter_ms);
}

void RaceMix::leave(MixState state) {
    bool& entered = entered_[static_cast<size_t>(state)];
    if (!entered) return;
    entered = false;
    if (state != state_) return;
    MixState next = MixState::Drift;
    int highest = 0;
    for (size_t i = 0; i < entered_.size(); ++i) {
        if (!entered_[i] || kStates[i].priority <= highest) continue;
        highest = kStates[i].priority;
        next = static_cast<MixState>(i);
    }
    fade_to(next, levels_of(state).leave_ms);
}

void RaceMix::fade_to(MixState state, int ms) {
    state_ = state;
    for (size_t c = 0; c < levels_.size(); ++c)
        levels_[c].start(levels_[c].value(), level_in(state, static_cast<SoundClass>(c)), static_cast<float>(ms));
}

void RaceMix::apply(Mixer& mixer) const {
    for (int c = 0; c < kSoundClasses; ++c) {
        const auto sound = static_cast<SoundClass>(c);
        mixer.set_class_level(sound, level(sound));
    }
}

}  // namespace nfsu::audio
