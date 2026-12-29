#include "audio/scrape_sounds.h"

#include <algorithm>
#include <utility>

#include "audio/hearing.h"
#include "audio/hit_voices.h"
#include "audio/voice_tone.h"
#include "audio/world_contact.h"

namespace nfsu::audio {
namespace {

constexpr float kVolume = 20000;      // of 0x7fff, 0x6f4f28
constexpr float kFastest = 40;        // m/s along the wall for the full strength, 0x6b643c
constexpr float kFullStrength = 127;  // 0x6ccb34
constexpr float kFade = 0.133f;       // s, 0x53081c
constexpr int kSample = 0;            // 0x531470, the bank has no other
constexpr float kHeld = kContactGap + kFade;

}  // namespace

ScrapeSounds::ScrapeSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed)
    : rules_(std::move(rules)),
      random_(seed),
      voices_{{Voice(LoopChannel::Scrape1), Voice(LoopChannel::Scrape2), Voice(LoopChannel::Scrape3),
               Voice(LoopChannel::Scrape4), Voice(LoopChannel::Scrape5)}} {}

void ScrapeSounds::push(const WorldHitSound& hit, const RaceSoundInput& in) {
    for (Voice& v : voices_) {
        if (v.rest <= kFade || !same_contact(v.hit, hit)) continue;  // one that fades is over
        v.hit = hit;
        v.rest = kHeld;
        return;
    }
    Voice* const voice = voice_for_hit(voices_, hit, in.ear);
    if (!voice) return;
    voice->hit = hit;
    voice->rest = kHeld;
    PatchState& rules = voice->rules.emplace(rules_, static_cast<uint32_t>(random_.below(INT32_MAX)));
    rules.set(ImpactParam::Pitch, kPatchPitchUnit);
    rules.set(ImpactParam::Sample, kSample);
    // The side stays the one of the start: the original averages it on, but never reads the result (0x530eb4).
    rules.set(ImpactParam::Azimuth, patch_azimuth(heard_angle(in.ear, in.look, hit.position)));
}

void ScrapeSounds::sound(Voice& voice, const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (voice.rest <= 0 || !voice.rules) {
        voice.loop.set({}, out);
        return;
    }
    const float left = (std::min)(1.0f, voice.rest / kFade);
    const float heard = heard_from(kContactReach, in.ear, in.look, voice.hit.position).volume;
    const float strength = std::clamp(voice.hit.sliding / kFastest, 0.0f, 1.0f);
    PatchState& rules = *voice.rules;
    rules.set(ImpactParam::Volume, static_cast<int>(kVolume * left * heard));
    rules.set(ImpactParam::Strength, static_cast<int>(strength * kFullStrength));
    rules.advance(dt);
    voice.loop.set(voice_tone(rules.voices().front(), Bank::Scrape), out);
}

void ScrapeSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (!rules_ || rules_->voice_count() == 0) return;
    for (Voice& v : voices_) v.rest = (std::max)(0.0f, v.rest - dt);
    for (const WorldHitSound& hit : in.world_hits)
        if (hit.other == WorldHitSound::kWall) push(hit, in);
    for (Voice& v : voices_) sound(v, in, dt, out);
}

void ScrapeSounds::mute(std::vector<SoundCommand>& out) const {
    for (const Voice& v : voices_) v.loop.mute(out);
}

}  // namespace nfsu::audio
