// The sound of a street prop a car runs into (engine/audio/prop_hit_sounds.h).
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "audio/prop_hit_sounds.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

PropHitSound hit_of(const char* kind, int prop = 0) {
    PropHitSound hit;
    hit.prop = prop;
    hit.smack_type = string_hash(kind);
    hit.speed = 21;
    hit.by_player = true;
    return hit;
}

std::vector<SoundCommand> starts(std::vector<SoundCommand> commands) {
    commands.erase(
        std::remove_if(commands.begin(), commands.end(), [](const SoundCommand& c) { return c.op != SoundOp::Once; }),
        commands.end());
    return commands;
}

std::vector<SoundCommand> frame(PropHitSounds& sounds, const std::vector<PropHitSound>& hits) {
    RaceSoundInput in;
    in.prop_hits = hits;
    std::vector<SoundCommand> out;
    sounds.update(in, kDt, out);
    return out;
}

void silence(PropHitSounds& sounds, int frames) {
    for (int i = 0; i < frames; ++i) frame(sounds, {});
}

}  // namespace

// 0x52f7b0
NFSU_TEST(audio_prop_hit_kinds) {
    struct Kind {
        const char* name;
        int first, last;
    };
    for (const Kind& k :
         {Kind{"GARBAGE_BAG", 1, 3}, Kind{"TRAFFIC_CONE", 4, 6}, Kind{"OIL_DRUM", 7, 8}, Kind{"SAW_HORSE", 9, 11},
          Kind{"SHOPPING_CART", 12, 13}, Kind{"ROAD_SIGN_METAL", 14, 16}, Kind{"PARKING_METER", 14, 16},
          Kind{"METAL_SMALL", 14, 16}, Kind{"METAL_BIG", 14, 16}, Kind{"NONE", 14, 16}, Kind{"ROAD_SIGN_WOOD", 17, 19},
          Kind{"MARKET_STALL", 17, 19}, Kind{"SANDWICH_BOARD", 17, 19}, Kind{"TRASHCAN", 20, 22},
          Kind{"WATER_DRUM", 23, 25}, Kind{"WOODBOX", 26, 28}, Kind{"METAL_FENCE", 29, 29}}) {
        PropHitSounds sounds(nullptr, 1);
        std::vector<int> slots;
        for (int i = 0; i <= k.last - k.first; ++i) {
            for (const SoundCommand& c : starts(frame(sounds, {hit_of(k.name)})))
                if (c.sample.bank == Bank::Impact) slots.push_back(c.sample.slot);
            silence(sounds, 90);
        }
        std::sort(slots.begin(), slots.end());
        bool each_once = static_cast<int>(slots.size()) == k.last - k.first + 1;
        for (size_t i = 0; each_once && i < slots.size(); ++i) each_once = slots[i] == k.first + static_cast<int>(i);
        check(each_once, std::string(k.name) + ": places " + std::to_string(k.first) + " to " + std::to_string(k.last) +
                             " in turn");
    }
}

NFSU_TEST(audio_prop_hit_rules) {
    PropHitSounds sounds(nullptr, 1);
    PropHitSound hit = hit_of("TRASHCAN");
    check(starts(frame(sounds, {hit})).size() == 1, "the first push sounds");
    size_t more = 0;
    for (int i = 0; i < 180; ++i) more += starts(frame(sounds, {hit})).size();
    check(more == 0, "and only that one while car and prop keep touching");
    silence(sounds, 21);
    check(starts(frame(sounds, {hit})).size() == 1, "after 0.3 s apart it is a new contact");

    PropHitSounds held(nullptr, 1);
    hit.speed = 0;
    check(starts(frame(held, {hit})).empty(), "a prop that holds is silent");

    PropHitSounds others(nullptr, 1);
    hit = hit_of("TRASHCAN");
    hit.by_player = false;
    hit.speed = 1.6f;  // strength 9 of 127
    check(starts(frame(others, {hit})).empty(), "another car, a faint hit: silent");
    hit.prop = 1;
    hit.speed = 2;
    check(starts(frame(others, {hit})).size() == 1, "another car, a harder hit");
    hit.prop = 2;
    hit.speed = 21;
    hit.position = {200, 0, 0};
    const std::vector<SoundCommand> away = starts(frame(others, {hit}));
    check(away.size() == 1 && away[0].volume < 0.01f, "200 m away: nothing to hear");
}

NFSU_TEST(audio_prop_hit_voices) {
    PropHitSounds sounds(nullptr, 1);
    std::vector<PropHitSound> row;
    for (int i = 0; i < 6; ++i) {
        row.push_back(hit_of("TRAFFIC_CONE", i));
        row.back().by_player = false;
        row.back().position = {10.0f + float(i), 0, 0};
    }
    check(starts(frame(sounds, row)).size() == 5, "five voices, the farthest prop of six stays silent");
    PropHitSound mine = hit_of("TRASHCAN", 9);
    mine.position = {30, 0, 0};
    const std::vector<SoundCommand> c = starts(frame(sounds, {mine}));
    check(c.size() == 1 && c[0].channel == LoopChannel::PropHit5, "the player's hit takes the voice of the farthest");
}

// 0x532440
NFSU_TEST(audio_prop_hit_water) {
    const auto water = [](const std::vector<SoundCommand>& commands) {
        std::vector<SoundCommand> out;
        for (const SoundCommand& c : commands)
            if (c.op == SoundOp::Shot && c.sample.bank == Bank::Road && c.sample.slot == 4) out.push_back(c);
        return out;
    };
    PropHitSounds sounds(nullptr, 1);
    PropHitSound drum = hit_of("WATER_DRUM", 5);
    drum.speed = 0;
    check(frame(sounds, {drum}).empty(), "a drum that holds is silent and keeps its water");
    silence(sounds, 90);
    drum.speed = 21;
    std::vector<SoundCommand> c = frame(sounds, {drum});
    check(starts(c).size() == 1 && water(c).size() == 1, "the first hit: the drum and its water");
    silence(sounds, 90);
    c = frame(sounds, {drum});
    check(starts(c).size() == 1 && water(c).empty(), "the second hit: only the drum");
    silence(sounds, 90);
    drum.prop = 6;
    drum.car_speed = 30;
    const std::vector<SoundCommand> fast = water(frame(sounds, {drum}));
    drum.prop = 7;
    drum.car_speed = 5;
    const std::vector<SoundCommand> slow = water(frame(sounds, {drum}));
    check(fast.size() == 1 && slow.size() == 1, "every drum has water of its own");
    check(std::fabs(slow[0].volume / fast[0].volume - 16000 / 32767.0f) < 0.001f, "a fast car makes it louder");

    PropHitSounds others(nullptr, 1);
    size_t wet = 0;
    int prop = 0;
    for (const char* kind : {"GARBAGE_BAG", "TRAFFIC_CONE", "OIL_DRUM", "SAW_HORSE", "SHOPPING_CART", "ROAD_SIGN_METAL",
                             "ROAD_SIGN_WOOD", "TRASHCAN", "WOODBOX", "METAL_FENCE", "NONE"}) {
        wet += water(frame(others, {hit_of(kind, prop++)})).size();
        silence(others, 90);
    }
    check(wet == 0, "no other prop has it");
}

// The curves of the bank: a hard hit is louder than a weak one, starts at once and sounds deeper.
NFSU_TEST_DATA(audio_prop_hit_strength) {
    const auto patch = SoundPatch::load(path_join(game_dir, "Sound/IG_GLOBAL/IMPACT_MB.abk"));
    check(patch->voice_count() == 1, "one voice");
    struct Heard {
        int first = 0, settled = 0, pitch = 0;
    };
    const auto play = [&](int strength) {
        PatchState state(patch, 7);
        state.set(ImpactParam::Volume, 0x7fff);
        state.set(ImpactParam::Pitch, kPatchPitchUnit);
        state.set(ImpactParam::Strength, strength);
        state.tick(10);
        Heard h{state.voices()[0].volume, 0, state.voices()[0].pitch};
        for (int i = 0; i < 30; ++i) state.tick(10);
        h.settled = state.voices()[0].volume;
        check(state.voices()[0].pitch == h.pitch, "the pitch is drawn once, strength " + std::to_string(strength));
        return h;
    };
    const Heard weak = play(20), hard = play(127);
    check(weak.settled > 10000 && hard.settled > weak.settled && hard.settled > 32000,
          "volume " + std::to_string(weak.settled) + " and " + std::to_string(hard.settled));
    check(weak.first < weak.settled / 2 && hard.first == hard.settled,
          "a weak hit fades in, a hard one starts at once");
    check(hard.pitch < weak.pitch - 500 && std::abs(hard.pitch - (kPatchPitchUnit - 379)) <= 151,
          "pitch " + std::to_string(weak.pitch) + " and " + std::to_string(hard.pitch));
    int lowest = 1 << 20, highest = 0;
    for (uint32_t i = 0; i < 50; ++i) {
        PatchState state(patch, i * 85899345u);  // spread, neighbouring seeds are alike
        state.set(ImpactParam::Pitch, kPatchPitchUnit);
        state.set(ImpactParam::Strength, 127);
        state.tick(10);
        lowest = std::min(lowest, state.voices()[0].pitch);
        highest = std::max(highest, state.voices()[0].pitch);
    }
    check(highest - lowest > 150 && highest - lowest <= 300, "the pitch varies by " + std::to_string(highest - lowest));
}
