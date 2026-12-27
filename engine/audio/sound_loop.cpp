#include "audio/sound_loop.h"

namespace nfsu::audio {
namespace {

constexpr float kAudible = 0.001f;

}  // namespace

void SoundLoop::set(const LoopTone& tone, std::vector<SoundCommand>& out) {
    if (tone.volume <= kAudible) {
        if (on_) out.push_back({SoundOp::Stop, channel_, sample_, 0, 1, 0});
        on_ = false;
        return;
    }
    const bool same = tone.sample.bank == sample_.bank && tone.sample.slot == sample_.slot;
    const SoundOp op = on_ && same ? SoundOp::Set : SoundOp::Start;
    sample_ = tone.sample;
    on_ = true;
    out.push_back({op, channel_, sample_, tone.volume, tone.pitch, tone.pan});
}

void SoundLoop::mute(std::vector<SoundCommand>& out) const {
    if (on_) out.push_back({SoundOp::Set, channel_, sample_, 0, 1, 0});
}

}  // namespace nfsu::audio
