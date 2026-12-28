#include "audio/menu_mix.h"

namespace nfsu::audio {
namespace {

constexpr float kUnderSpeech = 6300 / 32767.f;    // 0x7440a0
constexpr float kLowerMs = 250, kRaiseMs = 2000;  // 0x744068, 0x74406c
constexpr float kQuietSpeech = 0.2f;              // 0x6cc960

}  // namespace

void MenuMix::update(bool speaking, float speech_slider, float dt) {
    // The slider counts only when a line begins, as in the original.
    const bool lower = speaking && (lowered_ || speech_slider > kQuietSpeech);
    if (lower != lowered_) music_.start(music_.value(), lower ? kUnderSpeech : 1, lower ? kLowerMs : kRaiseMs);
    lowered_ = lower;
    music_.step(dt);
}

}  // namespace nfsu::audio
