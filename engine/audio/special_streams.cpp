#include "audio/special_streams.h"

#include <utility>

#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr float kTrainStartsWithin = 100;                             // m from the listener, 0x6f4500
constexpr SoundReaches kTrainReach{{80, 300}, {80, 200}, {20, 100}};  // m, 0x6f46c0
// Streams of a group (0x6f6b48). The volume of the groups played here is full (0x6f6fa8, taken by 0x539b70).
constexpr int kGroupSize = 3;

}  // namespace

SpecialStreams::SpecialStreams(Mixer& mixer, std::shared_ptr<StreamBank> streams, uint32_t seed)
    : mixer_(mixer), streams_(std::move(streams)), picker_(seed) {}

SpecialStreams::~SpecialStreams() {
    for (const auto& playing : voices_)
        if (playing) playing->voice->stop();
}

void SpecialStreams::update(const RaceSoundInput& in) {
    if (!streams_) return;
    for (auto& playing : voices_)
        if (playing && playing->voice->finished()) playing.reset();
    if (!in.paused) {
        start_train(in);
        start_wrecks(in);
    }
    steer(in);
}

void SpecialStreams::start_train(const RaceSoundInput& in) {
    if (train_played_ || !in.train) return;
    const Vec3 way = *in.train - in.ear;
    if (dot(way, way) > kTrainStartsWithin * kTrainStartsWithin) return;
    train_played_ = true;
    play(SpecialGroup::Train);
}

// 0x538281 to 0x538352: the engines of both players, then their crashes. A crash ruins the engine too, only the crash
// is heard then.
void SpecialStreams::start_wrecks(const RaceSoundInput& in) {
    for (size_t p = 0; p < in.wrecks.size(); ++p) {
        if (!in.wrecks[p].engine_blown || in.wrecks[p].totaled || played_[p].engine_blown) continue;
        played_[p].engine_blown = true;
        play(SpecialGroup::EngineBlown);
    }
    for (size_t p = 0; p < in.wrecks.size(); ++p) {
        if (!in.wrecks[p].totaled || played_[p].totaled) continue;
        played_[p].totaled = true;
        play(SpecialGroup::Totaled);
    }
}

// A third recording takes the voice of the higher group, the first one if both are the same. 0x538090 would first take
// a voice that has played for 5 s, but no code was found that counts this time, so it stays 0.
void SpecialStreams::play(SpecialGroup group) {
    const std::optional<Playing>&first = voices_[0], &second = voices_[1];
    const bool take_second = first && (!second || first->group < second->group);
    std::optional<Playing>& taken = take_second ? voices_[1] : voices_[0];
    if (taken) taken->voice->stop();
    const int number = static_cast<int>(group);
    const auto stream = static_cast<size_t>(number * kGroupSize + picker_.pick(number, kGroupSize));
    taken = Playing{group, stream,
                    mixer_.play(std::make_unique<StreamSource>(streams_, stream, false), 0.0f, SoundGroup::Effects,
                                SoundClass::SpecialStreams)};
}

// Only the train has a place in the world (0x53d49b), the others are heard in the middle at full volume.
void SpecialStreams::steer(const RaceSoundInput& in) {
    for (const auto& playing : voices_) {
        if (!playing) continue;
        Heard heard{1, 0};
        if (playing->group == SpecialGroup::Train && in.train)
            heard = heard_from(kTrainReach, in.ear, in.look, *in.train);
        playing->voice->set_volume(in.paused ? 0 : heard.volume);
        playing->voice->set_pan(heard.pan);
    }
}

}  // namespace nfsu::audio
