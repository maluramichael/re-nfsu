#include "audio/voice_tone.h"

#include <cmath>

namespace nfsu::audio {
namespace {

constexpr float kTurn = 6.28318531f;
constexpr float kAzimuthTurn = 65536;

}  // namespace

int patch_azimuth(float angle) {
    const float turn = -angle / kTurn;
    return static_cast<int>((turn - std::floor(turn)) * kAzimuthTurn);
}

LoopTone voice_tone(const PatchVoice& voice, Bank bank) {
    LoopTone tone;
    tone.sample = {bank, static_cast<uint8_t>(voice.slot)};
    tone.volume = voice.on ? static_cast<float>(voice.volume) / static_cast<float>(kPatchFullVolume) : 0.0f;
    tone.pitch = static_cast<float>(voice.pitch) / static_cast<float>(kPatchPitchUnit);
    tone.pan = std::sin(static_cast<float>(voice.azimuth) / kAzimuthTurn * kTurn);
    tone.once = voice.once;
    return tone;
}

}  // namespace nfsu::audio
