#include "audio/prop_hit_sounds.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "audio/hearing.h"
#include "audio/hit_voices.h"
#include "core/hash.h"

namespace nfsu::audio {
namespace {

constexpr float kContactGap = 0.3f;                          // s, 0x7000d8
constexpr float kFullSpeed = 21;                             // m/s, 0x6b640c * 0x6b646c
constexpr int kFullStrength = 127;                           // of the curves in the bank
constexpr int kFaintest = 10;                                // of kFullStrength, from hits without the player
constexpr int kVolume = 28500;                               // 0x6f4f24
constexpr SoundReaches kReach{{10, 60}, {8, 35}, {10, 60}};  // 0x6f4810
constexpr SampleRef kSpill{Bank::Road, 4};                   // FX_ROADNOISE, index 3 (0x53254c)
constexpr float kSpillVolume = 22000.0f / kPatchFullVolume;  // 0x6f4f2c
constexpr float kLevel = 0.7f;                               // own value: next to the other hits in our mixer
constexpr float kSounding = 1;                               // s, own value: the original asks the voice
constexpr float kFadeInFrom = 0.002f;                        // own value: a weak hit starts at silence
constexpr std::array<int, kPropSounds> kSamples{3, 3, 2, 3, 2, 3, 3, 3, 3, 3, 1};  // 0x52f7b0

int strength_of(const PropHitSound& hit) {
    return static_cast<int>(std::clamp(hit.speed / kFullSpeed, 0.0f, 1.0f) * static_cast<float>(kFullStrength));
}

float level_of(const PatchState& state) {
    return static_cast<float>(state.voices().front().volume) / static_cast<float>(kPatchFullVolume);
}

// How loud the water of a drum is, by the speed of the car: from 16000 at 15 mph to full at 60 mph (0x736750).
float spill_level(float car_speed) {
    constexpr float kSlow = 15, kFast = 60;  // mph
    constexpr float kLeast = 16000.0f / kPatchFullVolume;
    const float share = std::clamp((car_speed * kMphPerMs - kSlow) / (kFast - kSlow), 0.0f, 1.0f);
    return kLeast + (1 - kLeast) * share;
}

}  // namespace

PropSound prop_sound(uint32_t smack_type) {
    switch (smack_type) {  // names 0x6ef240
        case string_hash("GARBAGE_BAG"):
            return PropSound::GarbageBag;
        case string_hash("SHOPPING_CART"):
            return PropSound::ShoppingCart;
        case string_hash("METAL_FENCE"):
            return PropSound::MetalFence;
        case string_hash("TRAFFIC_CONE"):
            return PropSound::TrafficCone;
        case string_hash("WATER_DRUM"):
            return PropSound::WaterDrum;
        case string_hash("OIL_DRUM"):
            return PropSound::OilDrum;
        case string_hash("ROAD_SIGN_WOOD"):
        case string_hash("MARKET_STALL"):
        case string_hash("SANDWICH_BOARD"):
            return PropSound::WoodSign;
        case string_hash("SAW_HORSE"):
            return PropSound::SawHorse;
        case string_hash("WOODBOX"):
            return PropSound::WoodBox;
        case string_hash("TRASHCAN"):
            return PropSound::Trashcan;
        default:
            return PropSound::Metal;
    }
}

PropSamples prop_samples(PropSound kind) {
    PropSamples out;
    for (size_t k = 0; k < static_cast<size_t>(kind); ++k) out.first += kSamples[k];
    out.count = kSamples[static_cast<size_t>(kind)];
    return out;
}

PropHitSounds::PropHitSounds(std::shared_ptr<const SoundPatch> patch, uint32_t seed)
    : patch_(std::move(patch)),
      random_(seed),
      voices_{{Voice(LoopChannel::PropHit1), Voice(LoopChannel::PropHit2), Voice(LoopChannel::PropHit3),
               Voice(LoopChannel::PropHit4), Voice(LoopChannel::PropHit5)}} {}

bool PropHitSounds::still_sounds(int prop) const {
    return std::any_of(voices_.begin(), voices_.end(),
                       [&](const Voice& v) { return v.rest > 0 && v.hit.prop == prop; });
}

bool PropHitSounds::begins(const PropHitSound& hit) {
    for (Contact& c : contacts_) {
        if (c.car != hit.car || c.prop != hit.prop) continue;
        c.rest = kContactGap;
        return false;
    }
    contacts_.push_back({hit.car, hit.prop, kContactGap});
    return true;
}

// The original counts on before it plays, so the second sample of a kind is the first one heard (0x52f7b0).
uint8_t PropHitSounds::next_slot(PropSound kind) {
    const PropSamples samples = prop_samples(kind);
    int& turn = turn_[static_cast<size_t>(kind)];
    turn = (turn + 1) % samples.count;
    return static_cast<uint8_t>(samples.first + turn);
}

void PropHitSounds::play(Voice& voice, const PropHitSound& hit, const RaceSoundInput& in,
                         std::vector<SoundCommand>& out) {
    const int strength = strength_of(hit);
    voice.hit = hit;
    voice.rest = kSounding;
    voice.state.reset();
    LoopTone tone;
    tone.sample = {Bank::Impact, next_slot(prop_sound(hit.smack_type))};
    if (patch_) {
        voice.state.emplace(patch_, static_cast<uint32_t>(random_.below(1 << 24)));
        voice.state->set(ImpactParam::Volume, kVolume);
        voice.state->set(ImpactParam::Pitch, kPatchPitchUnit);
        voice.state->set(ImpactParam::Strength, strength);
        voice.state->tick(kPatchTickMs);
        const PatchVoice& first = voice.state->voices().front();
        voice.level = level_of(*voice.state);
        tone.pitch = static_cast<float>(first.pitch) / static_cast<float>(kPatchPitchUnit);
    } else {
        voice.level = static_cast<float>(kVolume * strength) / static_cast<float>(kPatchFullVolume * kFullStrength);
    }
    const Heard heard = heard_from(kReach, in.ear, in.look, hit.position);
    tone.volume = (std::max)(kFadeInFrom, kLevel * voice.level * heard.volume);
    tone.pan = heard.pan;
    voice.sound.play(tone, out);
    if (prop_sound(hit.smack_type) == PropSound::WaterDrum) spill(hit, heard, out);
}

// Once per drum. The original asks whether the drum has come loose (+0x4c0); one that holds makes no sound at all. Side
// and volume stay as they are at the start: nothing calls the update 0x5322b0.
void PropHitSounds::spill(const PropHitSound& hit, const Heard& heard, std::vector<SoundCommand>& out) {
    if (std::find(spilled_.begin(), spilled_.end(), hit.prop) != spilled_.end()) return;
    spilled_.push_back(hit.prop);
    const float volume = kLevel * kSpillVolume * spill_level(hit.car_speed) * heard.volume;
    out.push_back({SoundOp::Shot, LoopChannel{}, kSpill, volume, 1.0f, heard.pan});
}

void PropHitSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    for (Voice& v : voices_) {
        v.rest = (std::max)(0.0f, v.rest - dt);
        if (v.state) {
            v.state->advance(dt);
            v.level = level_of(*v.state);
        }
        const Heard heard = heard_from(kReach, in.ear, in.look, v.hit.position);
        v.sound.set(kLevel * v.level * heard.volume, heard.pan, dt, out);
    }
    for (Contact& c : contacts_) c.rest -= dt;
    contacts_.erase(std::remove_if(contacts_.begin(), contacts_.end(), [](const Contact& c) { return c.rest <= 0; }),
                    contacts_.end());
    for (const PropHitSound& hit : in.prop_hits) {
        if (!begins(hit)) continue;
        const int strength = strength_of(hit);
        if (strength == 0 || (!hit.by_player && strength < kFaintest)) continue;
        if (still_sounds(hit.prop)) continue;
        if (Voice* voice = voice_for_hit(voices_, hit, in.ear)) play(*voice, hit, in, out);
    }
}

void PropHitSounds::mute(std::vector<SoundCommand>& out) const {
    for (const Voice& v : voices_) v.sound.mute(out);
}

}  // namespace nfsu::audio
