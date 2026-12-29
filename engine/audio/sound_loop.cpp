#include "audio/sound_loop.h"

namespace nfsu::audio {
namespace {

constexpr float kAudible = 0.001f;
constexpr float kLongestShot = 4;  // s, the longest held sample at its lowest pitch

}  // namespace

void SoundLoop::set(const LoopTone& tone, std::vector<SoundCommand>& out) {
    if (tone.volume <= kAudible) {
        if (on_) out.push_back({SoundOp::Stop, channel_, sample_, 0, 1, 0});
        on_ = false;
        return;
    }
    const bool same = tone.sample.bank == sample_.bank && tone.sample.slot == sample_.slot;
    const SoundOp begin = tone.once ? SoundOp::Once : SoundOp::Start;
    const SoundOp op = on_ && same ? SoundOp::Set : begin;
    sample_ = tone.sample;
    on_ = true;
    out.push_back({op, channel_, sample_, tone.volume, tone.pitch, tone.pan, tone.sound_class});
}

void SoundLoop::mute(std::vector<SoundCommand>& out) const {
    if (on_) out.push_back({SoundOp::Set, channel_, sample_, 0, 1, 0});
}

void HeldShot::play(const LoopTone& tone, std::vector<SoundCommand>& out) {
    if (tone.volume <= kAudible) return;
    tone_ = tone;
    rest_ = kLongestShot;
    out.push_back({SoundOp::Once, channel_, tone.sample, tone.volume, tone.pitch, tone.pan, tone.sound_class});
}

void HeldShot::set(float volume, float pan, float dt, std::vector<SoundCommand>& out) {
    if (rest_ <= 0) return;
    rest_ -= dt;
    tone_.volume = volume;
    tone_.pan = pan;
    out.push_back({SoundOp::Set, channel_, tone_.sample, volume, tone_.pitch, pan});
}

void HeldShot::mute(std::vector<SoundCommand>& out) const {
    if (rest_ > 0) out.push_back({SoundOp::Set, channel_, tone_.sample, 0, tone_.pitch, tone_.pan});
}

}  // namespace nfsu::audio
