#include "audio/world_hit_sounds.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/hearing.h"
#include "audio/hit_voices.h"
#include "audio/impact_tone.h"

namespace nfsu::audio {
namespace {

constexpr float kContactGap = 0.3f;                           // s, 0x7000d8
constexpr float kSameWall = 0.8f;                             // cosine between two impulses, 0x6cc95c
constexpr SoundReaches kReach{{10, 80}, {10, 30}, {10, 30}};  // 0x6f47a0
constexpr float kSounding = 1;                                // s, own value: the original asks the voice

struct HitKind {
    int first_sample, samples;  // in turn
    int volume;                 // 0x6f4f08
    float full_impulse;         // t*m/s, 3 (0x6b642c, 0x6b644c) times the factor in 0x6b6450
};
constexpr HitKind kWallEnd{9, 3, 0x7fff, 51}, kWallSide{5, 4, 22000, 39};
constexpr HitKind kCarEnd{9, 3, 0x7fff, 36}, kCarSide{5, 4, 22500, 3};
constexpr std::array<HitKind, 4> kHitKinds{kWallEnd, kWallSide, kCarEnd, kCarSide};

size_t kind_of(const WorldHitSound& hit) {
    return (hit.other == WorldHitSound::kWall ? 0 : 2) + (hit.part == HitPart::Side ? 1 : 0);
}

bool same_contact(const WorldHitSound& a, const WorldHitSound& b) {
    if (a.other == WorldHitSound::kWall && b.other == WorldHitSound::kWall)
        return a.car == b.car && std::fabs(dot(a.direction, b.direction)) > kSameWall;
    return std::minmax(a.car, a.other) == std::minmax(b.car, b.other);
}

}  // namespace

WorldHitSounds::WorldHitSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed)
    : rules_(std::move(rules)),
      random_(seed),
      voices_{{Voice(LoopChannel::WorldHit1), Voice(LoopChannel::WorldHit2), Voice(LoopChannel::WorldHit3),
               Voice(LoopChannel::WorldHit4), Voice(LoopChannel::WorldHit5)}} {}

bool WorldHitSounds::begins(const WorldHitSound& hit) {
    for (Contact& c : contacts_) {
        if (!same_contact(c.hit, hit)) continue;
        c = {hit, kContactGap};  // a wall may bend: the next hit is compared with this one
        return false;
    }
    contacts_.push_back({hit, kContactGap});
    return true;
}

void WorldHitSounds::play(Voice& voice, const WorldHitSound& hit, const RaceSoundInput& in,
                          std::vector<SoundCommand>& out) {
    const size_t k = kind_of(hit);
    const HitKind& kind = kHitKinds[k];
    turn_[k] = (turn_[k] + 1) % kind.samples;  // counts on before it plays, as the original
    const float strength = std::clamp(hit.impulse / kind.full_impulse, 0.0f, 1.0f);
    LoopTone tone = impact_tone(rules_, {kind.first_sample + turn_[k], kind.volume, strength},
                                static_cast<uint32_t>(random_.below(INT32_MAX)));
    const Heard heard = heard_from(kReach, in.ear, in.look, hit.position);
    voice.hit = hit;
    voice.rest = kSounding;
    voice.level = tone.volume;
    tone.volume *= heard.volume;
    tone.pan = heard.pan;
    tone.sound_class = SoundClass::Impacts;
    voice.sound.play(tone, out);
}

void WorldHitSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    if (!rules_) return;
    for (Voice& v : voices_) {
        v.rest = (std::max)(0.0f, v.rest - dt);
        const Heard heard = heard_from(kReach, in.ear, in.look, v.hit.position);
        v.sound.set(v.level * heard.volume, heard.pan, dt, out);
    }
    for (Contact& c : contacts_) c.rest -= dt;
    contacts_.erase(std::remove_if(contacts_.begin(), contacts_.end(), [](const Contact& c) { return c.rest <= 0; }),
                    contacts_.end());
    for (const WorldHitSound& hit : in.world_hits) {
        if (!begins(hit)) continue;
        if (Voice* voice = voice_for_hit(voices_, hit, in.ear)) play(*voice, hit, in, out);
    }
}

void WorldHitSounds::mute(std::vector<SoundCommand>& out) const {
    for (const Voice& v : voices_) v.sound.mute(out);
}

}  // namespace nfsu::audio
