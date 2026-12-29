#include "audio/train_sound.h"

#include "audio/hearing.h"

namespace nfsu::audio {
namespace {

constexpr float kStartsWithin = 100;                             // m from the listener, 0x6f4500
constexpr SoundReaches kReach{{80, 300}, {80, 200}, {20, 100}};  // m, 0x6f46c0
// Group 3 of the bank (0x53826f), 9 to 11 are three times the same. Its volume is full (list at 0x6f6fa8, taken by
// 0x539b70), so only the distance and the class make it quieter.
constexpr size_t kStream = 9;

}  // namespace

TrainSound::TrainSound(Mixer& mixer, std::shared_ptr<StreamBank> streams)
    : mixer_(mixer), streams_(std::move(streams)) {}

TrainSound::~TrainSound() {
    if (voice_) voice_->stop();
}

void TrainSound::update(const RaceSoundInput& in) {
    if (!in.train || !streams_) return;
    if (!voice_) {
        const Vec3 way = *in.train - in.ear;
        if (in.paused || dot(way, way) > kStartsWithin * kStartsWithin) return;
        voice_ = mixer_.play(std::make_unique<StreamSource>(streams_, kStream, false), 0.0f, SoundGroup::Effects,
                             SoundClass::Train);
    }
    const Heard heard = heard_from(kReach, in.ear, in.look, *in.train);
    voice_->set_volume(in.paused ? 0 : heard.volume);
    voice_->set_pan(heard.pan);
}

}  // namespace nfsu::audio
