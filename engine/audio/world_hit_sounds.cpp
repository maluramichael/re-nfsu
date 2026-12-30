#include "audio/world_hit_sounds.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/hearing.h"
#include "audio/hit_voices.h"
#include "audio/impact_tone.h"
#include "audio/world_contact.h"

namespace nfsu::audio {
namespace {

constexpr float kSounding = 1;  // s, own value: the original asks the voice

struct HitKind {
    int first_sample, samples;  // in turn
    int volume;                 // 0x6f4f08
    float full_impulse;         // t*m/s, 3 (0x6b642c, 0x6b644c) times the factor in 0x6b6450
    size_t turn;                // its counter: a roof shares the one of the sides (0x78ea90)
};
constexpr HitKind kWallEnd{9, 3, 0x7fff, 51, 0}, kWallSide{5, 4, 22000, 39, 1};
constexpr HitKind kRoof{5, 4, 22000, 3, 1}, kFloor{0, 3, 20000, 3, 2};
constexpr HitKind kCarEnd{9, 3, 0x7fff, 36, 3}, kCarSide{5, 4, 22500, 3, 4};

constexpr float kVertical = 0.707f;    // of the impulse, 0x6ccc68
constexpr float kSameImpulse = 0.95f;  // cosine, 0x6cc968
constexpr float kSamePlace = 1;        // m, 0x6cc7bc

const HitKind& kind_of(const WorldHitSound& hit) {
    if (hit.other != WorldHitSound::kWall) return hit.part == HitPart::Side ? kCarSide : kCarEnd;
    switch (hit.part) {
        case HitPart::Side:
            return kWallSide;
        case HitPart::Roof:
            return kRoof;
        case HitPart::Floor:
            return kFloor;
        case HitPart::End:
            break;
    }
    return kWallEnd;
}

}  // namespace

WorldHitSounds::WorldHitSounds(std::shared_ptr<const SoundPatch> rules, uint32_t seed)
    : rules_(std::move(rules)),
      random_(seed),
      voices_{{Voice(LoopChannel::WorldHit1), Voice(LoopChannel::WorldHit2), Voice(LoopChannel::WorldHit3),
               Voice(LoopChannel::WorldHit4), Voice(LoopChannel::WorldHit5)}} {}

// 0x531ff0: a car on the road meets one polygon after the other. It stays silent when it is hit from below or above as
// at the last sound, or on its side as by another contact it still has. Two cars have no such rule.
bool WorldHitSounds::repeats(const WorldHitSound& hit) const {
    if (hit.other != WorldHitSound::kWall) return false;
    const Vec3 way = hit.position - last_.position;
    if (std::fabs(hit.direction.z) > kVertical && dot(hit.direction, last_.direction) > kSameImpulse &&
        dot(way, way) < kSamePlace * kSamePlace)
        return true;
    return hit.part == HitPart::Side && std::any_of(contacts_.begin(), contacts_.end(), [&hit](const Contact& c) {
               return c.hit.part == HitPart::Side && c.hit.other == WorldHitSound::kWall && c.hit.car == hit.car &&
                      std::fabs(dot(c.hit.direction, hit.direction)) > kSameDirection;
           });
}

// A contact that starts as a repeat stays silent until it is over (0x531150).
bool WorldHitSounds::begins(const WorldHitSound& hit) {
    for (Contact& c : contacts_) {
        if (!same_contact(c.hit, hit)) continue;
        c = {hit, kContactGap};  // a wall may bend: the next hit is compared with this one
        return false;
    }
    const bool sounds = !repeats(hit);
    contacts_.push_back({hit, kContactGap});
    return sounds;
}

void WorldHitSounds::play(Voice& voice, const WorldHitSound& hit, const RaceSoundInput& in,
                          std::vector<SoundCommand>& out) {
    const HitKind& kind = kind_of(hit);
    int& turn = turn_[kind.turn];
    turn = (turn + 1) % kind.samples;  // counts on before it plays, as the original
    const float strength = std::clamp(hit.impulse / kind.full_impulse, 0.0f, 1.0f);
    LoopTone tone = impact_tone(rules_, {kind.first_sample + turn, kind.volume, strength},
                                static_cast<uint32_t>(random_.below(INT32_MAX)));
    const Heard heard = heard_from(kContactReach, in.ear, in.look, hit.position);
    voice.hit = hit;
    last_ = hit;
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
        const Heard heard = heard_from(kContactReach, in.ear, in.look, v.hit.position);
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
