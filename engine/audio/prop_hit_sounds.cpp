#include "audio/prop_hit_sounds.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

#include "audio/hearing.h"
#include "core/hash.h"
#include "core/log.h"

namespace nfsu::audio {
namespace {

constexpr float kContactGap = 0.3f;                          // s, 0x7000d8
constexpr float kFullSpeed = 21;                             // m/s, 0x6b640c * 0x6b646c
constexpr int kFullStrength = 127;                           // of the curves in the bank
constexpr int kFaintest = 10;                                // of kFullStrength, from hits without the player
constexpr int kVolume = 28500;                               // 0x6f4f24
constexpr float kFullVolume = 32767;                         //
constexpr SoundReaches kReach{{10, 60}, {8, 35}, {10, 60}};  // 0x6f4810
constexpr SampleRef kSpill{Bank::Road, 4};                   // FX_ROADNOISE, index 3 (0x53254c)
constexpr float kSpillVolume = 22000 / kFullVolume;          // 0x6f4f2c
constexpr float kTickMs = 10;                                // of the curves, 0x651edf
constexpr float kLevel = 0.7f;                               // own value: next to the other hits in our mixer
constexpr float kSounding = 1;                               // s, own value: the original asks the voice
constexpr float kFadeInFrom = 0.002f;                        // own value: a weak hit starts at silence
constexpr std::array<int, kPropSounds> kSamples{3, 3, 2, 3, 2, 3, 3, 3, 3, 3, 1};  // 0x52f7b0

int strength_of(const PropHitSound& hit) {
    return static_cast<int>(std::clamp(hit.speed / kFullSpeed, 0.0f, 1.0f) * static_cast<float>(kFullStrength));
}

float distance_to(const PropHitSound& hit, const Vec3& ear) {
    const Vec3 way = hit.position - ear;
    return std::sqrt(dot(way, way));
}

float heard(const PropHitSound& hit, const RaceSoundInput& in) {
    return distance_volume(kReach, distance_to(hit, in.ear), heard_angle(in.ear, in.look, hit.position));
}

float pan_of(const PropHitSound& hit, const RaceSoundInput& in) {
    return -std::sin(heard_angle(in.ear, in.look, hit.position));
}

// Moves the curves on by whole ticks and returns the volume, 0..1. unspent: ms left over from the last call.
float advance(PatchState& state, float& unspent, float dt) {
    unspent += dt * 1000;
    const int ticks = static_cast<int>(unspent / kTickMs);
    unspent -= static_cast<float>(ticks) * kTickMs;
    for (int i = 0; i < ticks; ++i) state.tick(kTickMs);
    return static_cast<float>(state.voices().front().volume) / kFullVolume;
}

// How loud the water of a drum is, by the speed of the car: from 16000 at 15 mph to full at 60 mph (0x736750).
float spill_level(float car_speed) {
    constexpr float kSlow = 15, kFast = 60;  // mph
    constexpr float kLeast = 16000 / kFullVolume;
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

std::shared_ptr<const SoundPatch> load_impact_patch(const std::string& path) {
    try {
        return SoundPatch::load(path);
    } catch (const std::exception& e) {
        log_line("Street prop sound: %s", e.what());
        return nullptr;
    }
}

PropHitSounds::PropHitSounds(std::shared_ptr<const SoundPatch> patch, uint32_t seed)
    : patch_(std::move(patch)),
      random_(seed),
      voices_{{Voice(LoopChannel::PropHit1), Voice(LoopChannel::PropHit2), Voice(LoopChannel::PropHit3),
               Voice(LoopChannel::PropHit4), Voice(LoopChannel::PropHit5)}} {}

bool PropHitSounds::begins(const PropHitSound& hit) {
    for (Contact& c : contacts_) {
        if (c.car != hit.car || c.prop != hit.prop) continue;
        c.rest = kContactGap;
        return false;
    }
    contacts_.push_back({hit.car, hit.prop, kContactGap});
    return true;
}

// A free voice, or the one that matters least: the player's own hits come first, then the nearest.
PropHitSounds::Voice* PropHitSounds::voice_for(const PropHitSound& hit, const Vec3& ear) {
    for (const Voice& v : voices_)
        if (v.rest > 0 && v.hit.prop == hit.prop) return nullptr;  // this prop still sounds
    const auto matters_less = [&](const PropHitSound& a, const PropHitSound& b) {
        if (a.by_player != b.by_player) return b.by_player;
        return distance_to(a, ear) > distance_to(b, ear);
    };
    Voice* least = &voices_[0];
    for (Voice& v : voices_) {
        if (v.rest <= 0) return &v;
        if (matters_less(v.hit, least->hit)) least = &v;
    }
    return matters_less(least->hit, hit) ? least : nullptr;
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
    voice.unspent = 0;
    voice.state.reset();
    LoopTone tone;
    tone.sample = {Bank::Impact, next_slot(prop_sound(hit.smack_type))};
    if (patch_) {
        voice.state.emplace(patch_, static_cast<uint32_t>(random_.below(1 << 24)));
        voice.state->set(ImpactParam::Volume, kVolume);
        voice.state->set(ImpactParam::Pitch, kPatchPitchUnit);
        voice.state->set(ImpactParam::Strength, strength);
        voice.state->tick(kTickMs);
        const PatchVoice& first = voice.state->voices().front();
        voice.level = static_cast<float>(first.volume) / kFullVolume;
        tone.pitch = static_cast<float>(first.pitch) / static_cast<float>(kPatchPitchUnit);
    } else {
        voice.level = static_cast<float>(kVolume * strength) / (kFullVolume * static_cast<float>(kFullStrength));
    }
    tone.volume = (std::max)(kFadeInFrom, kLevel * voice.level * heard(hit, in));
    tone.pan = pan_of(hit, in);
    voice.sound.play(tone, out);
    if (prop_sound(hit.smack_type) == PropSound::WaterDrum) spill(hit, in, out);
}

// Once per drum. The original asks whether the drum has come loose (+0x4c0); one that holds makes no sound at all. Side
// and volume stay as they are at the start: nothing calls the update 0x5322b0.
void PropHitSounds::spill(const PropHitSound& hit, const RaceSoundInput& in, std::vector<SoundCommand>& out) {
    if (std::find(spilled_.begin(), spilled_.end(), hit.prop) != spilled_.end()) return;
    spilled_.push_back(hit.prop);
    const float volume = kLevel * kSpillVolume * spill_level(hit.car_speed) * heard(hit, in);
    out.push_back({SoundOp::Shot, LoopChannel{}, kSpill, volume, 1.0f, pan_of(hit, in)});
}

void PropHitSounds::update(const RaceSoundInput& in, float dt, std::vector<SoundCommand>& out) {
    for (Voice& v : voices_) {
        v.rest = (std::max)(0.0f, v.rest - dt);
        if (v.state) v.level = advance(*v.state, v.unspent, dt);
        v.sound.set(kLevel * v.level * heard(v.hit, in), pan_of(v.hit, in), dt, out);
    }
    for (Contact& c : contacts_) c.rest -= dt;
    contacts_.erase(std::remove_if(contacts_.begin(), contacts_.end(), [](const Contact& c) { return c.rest <= 0; }),
                    contacts_.end());
    for (const PropHitSound& hit : in.prop_hits) {
        if (!begins(hit)) continue;
        const int strength = strength_of(hit);
        if (strength == 0 || (!hit.by_player && strength < kFaintest)) continue;
        if (Voice* voice = voice_for(hit, in.ear)) play(*voice, hit, in, out);
    }
}

void PropHitSounds::mute(std::vector<SoundCommand>& out) const {
    for (const Voice& v : voices_) v.sound.mute(out);
}

}  // namespace nfsu::audio
