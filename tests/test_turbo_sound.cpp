// The turbocharger (engine/audio/turbo_sound.h): its pressure, when it whistles and blows off, and what the program in
// the bank of the player's copy makes of it.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "audio/game_sounds.h"
#include "audio/sound_bank.h"
#include "audio/sound_patch.h"
#include "audio/turbo_sound.h"
#include "check.h"
#include "core/file.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr const char* kBanks[] = {"TURBO_00",  "TURBO_01",  "TURBO_02",  "TURBO_00A", "TURBO_01A", "TURBO_02A",
                                  "TURBO_00B", "TURBO_01B", "TURBO_02B", "TURBO_00C", "TURBO_01C", "TURBO_02C"};
constexpr TurboSetup kSetup{{20000, 30000, 40}, 0.1f, {}};

RaceSoundInput driving(float rpm, float throttle) {
    RaceSoundInput in;
    in.rpm = rpm;
    in.rpm_share = rpm / 10000;
    in.throttle = throttle;
    in.load = throttle * 100;
    return in;
}

std::vector<SoundCommand> run(TurboSound& turbo, const RaceSoundInput& in, double seconds) {
    std::vector<SoundCommand> out;
    for (int k = 0; k < static_cast<int>(std::lround(seconds / kDt)); ++k) turbo.update(in, kDt, out);
    return out;
}

int count(const std::vector<SoundCommand>& all, SoundOp op, int first_slot, int last_slot) {
    return static_cast<int>(std::count_if(all.begin(), all.end(), [&](const SoundCommand& c) {
        return c.op == op && c.sample.slot >= first_slot && c.sample.slot <= last_slot;
    }));
}

float loudest(const std::vector<SoundCommand>& all) {
    float v = 0;
    for (const SoundCommand& c : all) v = (std::max)(v, c.volume);
    return v;
}

// One sample per kind, as loud as the program is told. The hard blow-off lasts so many seconds, the other one 1 s.
std::shared_ptr<const SoundPatch> plain_turbo(double hard_seconds = 1) {
    nfsu::test::SoundModule m;
    const uint32_t params = m.params(6);
    const uint32_t voice = params + 6 * 4;
    m.wire(params + 4 * static_cast<uint32_t>(TurboParam::Kind), voice + 0x14);
    m.wire(params + 4 * static_cast<uint32_t>(TurboParam::Volume), voice + 0x30);
    m.wire(params + 4 * static_cast<uint32_t>(TurboParam::Azimuth), voice + 0x3c);
    m.voice({1, 2, 3});
    m.lengths({0, 1, hard_seconds});
    return m.patch();
}

struct Told {
    int kind = 0;
    int pressure = 1024;
    int rpm = 5000;
    int engine_side = 0;
};

PatchVoice voice(const std::shared_ptr<const SoundPatch>& patch, const Told& told, uint32_t seed = 1) {
    PatchState s(patch, seed);
    s.set(TurboParam::Kind, told.kind);
    s.set(TurboParam::Volume, kPatchFullVolume);
    s.set(TurboParam::Pressure, told.pressure);
    s.set(TurboParam::EngineSide, told.engine_side);
    s.set(TurboParam::EngineRpm, told.rpm);
    s.advance(0.1f);
    return s.voices().front();
}

std::shared_ptr<const SoundPatch> load(const std::string& game_dir, const std::string& bank) {
    return SoundPatch::load(path_join(game_dir, "Sound/TURBO/" + bank + "_MB.abk"), "FX_TURBO_01");
}

constexpr double kLift = 0.8;  // s from one lift of the throttle to the next

struct BlowOffs {
    SoundCommand first;
    double gap = 0;  // s to the second one
};

// Of a driver who opens and closes the throttle all the time.
BlowOffs two_blow_offs(TurboSound& turbo) {
    constexpr int kOpen = 12, kPeriod = 48;  // frames
    run(turbo, driving(7000, 1), 2);
    BlowOffs out;
    int first = -1;
    for (int frame = 0; frame < 10 * 60; ++frame) {
        std::vector<SoundCommand> c;
        turbo.update(driving(7000, frame % kPeriod >= kPeriod - kOpen ? 1.0f : 0.0f), kDt, c);
        const auto shot = std::find_if(c.begin(), c.end(), [](const SoundCommand& s) { return s.op == SoundOp::Shot; });
        if (shot == c.end()) continue;
        if (first >= 0) {
            out.gap = (frame - first) * double{kDt};
            return out;
        }
        first = frame;
        out.first = *shot;
    }
    return out;
}

}  // namespace

NFSU_TEST(audio_turbo) {
    TurboSetup without = kSetup;
    without.peak = 0;
    TurboSound none(without, plain_turbo(), 1);
    check(run(none, driving(7000, 1), 2).empty(), "without a turbo: nothing");
    TurboSound silent(kSetup, nullptr, 1);
    check(run(silent, driving(7000, 1), 2).empty(), "without the program of the bank: nothing");

    TurboSound turbo(kSetup, plain_turbo(), 1);
    std::vector<SoundCommand> c = run(turbo, driving(7000, 1), 2);
    check(count(c, SoundOp::Start, 1, 1) == 1 && count(c, SoundOp::Shot, 2, 4) == 0, "throttle: the whistle starts");
    check(std::fabs(loudest(c) - 20000 / 32767.f) < 0.01f, "at full pressure as loud as the record says");
    check(c.front().volume < 0.2f, "and it rises");
    c = run(turbo, driving(7000, 1), 3);
    check(c.back().volume < 0.7f * loudest(c) + 0.2f && c.back().volume < 0.65f * 20000 / 32767.f,
          "after a while at the limit it gets quieter");
    c = run(turbo, driving(7000, 0), 1);
    check(count(c, SoundOp::Shot, 3, 3) == 1 && count(c, SoundOp::Shot, 2, 2) == 0,
          "throttle closed at full pressure: one hard blow-off");
    check(count(c, SoundOp::Stop, 1, 1) == count(c, SoundOp::Start, 1, 1) + 1, "and the whistle ends");
    check(count(run(turbo, driving(7000, 0), 3), SoundOp::Shot, 2, 4) == 0, "and no second one");
}

// The next blow-off waits for the sample of the last one and comes with the first throttle lift after it.
NFSU_TEST(audio_turbo_blow_off_ends) {
    for (const double seconds : {0.5, 1.9, 3.0}) {
        TurboSound turbo(kSetup, plain_turbo(seconds), 1);
        const double gap = two_blow_offs(turbo).gap;
        check(gap >= seconds && gap < seconds + kLift + 0.1,
              "turbo: sample of " + std::to_string(seconds) + " s, next blow-off after " + std::to_string(gap) + " s");
    }
}

NFSU_TEST(audio_turbo_variants) {
    const auto bank = [](int level, int brand) {
        RaceCarSound car;
        car.turbo_level = level;
        car.turbo_brand = brand;
        const std::string path = race_sound_paths("game", car)[static_cast<size_t>(Bank::Turbo)];
        return path.substr(path.find("TURBO_"));
    };
    check(bank(0, 0) == "TURBO_00_MB.abk" && bank(3, 0) == "TURBO_02_MB.abk", "turbo: no brand, plain bank");
    check(bank(1, 6) == "TURBO_00_MB.abk" && bank(1, 20) == "TURBO_00A_MB.abk" && bank(2, 22) == "TURBO_01B_MB.abk" &&
              bank(3, 46) == "TURBO_02C_MB.abk" && bank(3, 50) == "TURBO_02C_MB.abk",
          "turbo: the brand picks the variant");
}

NFSU_TEST(audio_turbo_place) {
    const auto heard_at = [](const Vec3& ear) {
        TurboSound turbo(kSetup, plain_turbo(), 1);
        RaceSoundInput in = driving(7000, 1);
        in.ear = ear;
        return run(turbo, in, 1);
    };
    const auto whistle = [&](const Vec3& ear) { return heard_at(ear).back(); };
    check(heard_at({-30, 0, 0}).empty(), "turbo: silent at 30 m");
    const SoundCommand close = whistle({}), behind = whistle({-6, 0, 0}), left = whistle({0, 6, 0});
    check(behind.volume > 0.3f * close.volume && behind.volume < 0.9f * close.volume,
          "turbo: quieter behind the car, " + std::to_string(behind.volume) + " of " + std::to_string(close.volume));
    check(left.pan > 0.9f && std::fabs(behind.pan) < 0.01f,
          "turbo: the camera looks along x, left of the car: the sound comes from the right");
}

NFSU_TEST(audio_turbo_pressure) {
    TurboBoost boost(0.1f);
    boost.update(0, 1, kDt);
    check(std::fabs(boost.value() + 0.25f * TurboBoost::kFullValue) < 1e-4f, "idle: a quarter below zero");
    for (int k = 0; k < 120; ++k) boost.update(1, 0.8f, kDt);
    check(std::fabs(boost.value() - TurboBoost::kFullValue) < 1e-4f, "full pressure");
    float lowest = 0;
    for (int k = 0; k < 60; ++k) {
        boost.update(0, 0.8f, kDt);
        lowest = (std::min)(lowest, boost.value());
    }
    check(lowest >= -0.5f * TurboBoost::kFullValue - 1e-4f, "the swing stays in its bounds");
    check(boost.value() < 0, "released");
}

NFSU_TEST(audio_engine_side) {
    const EngineSideRule rule{200, 900};
    const Vec3 ahead{1, 0, 0};
    check(engine_side(rule, {false, {-6, 0, 2}, {}, ahead}) == 200, "behind the car: the value of the record");
    check(engine_side(rule, {false, {0, 6, 2}, {}, ahead}) == 712, "beside it: a quarter turn more");
    check(engine_side(rule, {false, {6, 0, 2}, {}, ahead}) == kFullEngineSide, "in front: all of the engine");
    check(engine_side(rule, {true, {6, 0, 2}, {}, ahead}) == 900, "hood camera: a value of its own");
}

// Which sample sounds for what, the same in all three banks: place 1 whistles, 2 blows off, 3 and 4 blow off hard.
NFSU_TEST_DATA(audio_turbo_samples) {
    for (const std::string bank : kBanks) {
        const auto patch = load(game_dir, bank);
        check(patch->voice_count() == 1, bank + ": one voice");
        check(voice(patch, {0}).slot == 1 && voice(patch, {1}).slot == 2, bank + ": places of whistle and blow-off");
        int third = 0, fourth = 0;
        for (uint32_t i = 0; i < 64; ++i) {
            const int slot = voice(patch, {2}, i * 0x04000001u).slot;
            third += slot == 3 ? 1 : 0;
            fourth += slot == 4 ? 1 : 0;
        }
        check(third > 0 && fourth > 0 && third + fourth == 64,
              bank + ": hard blow-off at place 3 or 4, " + std::to_string(third) + " and " + std::to_string(fourth));
        const PatchVoice little = voice(patch, {0, 100}), much = voice(patch, {0, 1024});
        check(little.on && much.volume > 2 * little.volume, bank + ": louder with the pressure");
        for (const int kind : {0, 1, 2})
            check(10 * voice(patch, {kind, 1024, 9000}).pitch > 11 * voice(patch, {kind, 1024, 2000}).pitch,
                  bank + ": higher with the engine speed, kind " + std::to_string(kind));
        check(10 * voice(patch, {0, 1024, 5000, 1024}).volume < 7 * voice(patch, {0, 1024, 5000, 0}).volume,
              bank + ": quieter from the side of the engine");
    }
}

// Many blow-offs of one race: both hard samples are heard.
NFSU_TEST_DATA(audio_turbo_blow_offs) {
    TurboSound turbo(kSetup, load(game_dir, "TURBO_00"), 1);
    int third = 0, fourth = 0;
    for (int i = 0; i < 40; ++i) {
        run(turbo, driving(7000, 1), 2);
        const std::vector<SoundCommand> c = run(turbo, driving(7000, 0), 2);
        third += count(c, SoundOp::Shot, 3, 3);
        fourth += count(c, SoundOp::Shot, 4, 4);
    }
    check(third + fourth == 40 && third >= 8 && fourth >= 8,
          "turbo: hard blow-offs " + std::to_string(third) + " and " + std::to_string(fourth));
}

// The same with the samples of the player's banks, from less than half a second to almost two.
NFSU_TEST_DATA(audio_turbo_blow_off_lengths) {
    double shortest = 10, longest = 0;
    for (const std::string name : kBanks) {
        const SoundBank bank = SoundBank::load(path_join(game_dir, "Sound/TURBO/" + name + "_MB.abk"));
        for (uint32_t seed = 1; seed <= 6; ++seed) {
            TurboSound turbo(kSetup, load(game_dir, name), seed);
            const BlowOffs heard = two_blow_offs(turbo);
            const BankSample* sample = bank.find_slot(heard.first.sample.slot);
            check(sample && heard.gap > 0, name + ": blows off twice");
            if (!sample) continue;
            const double length =
                static_cast<double>(sample->header.sample_count) / sample->header.rate / double{heard.first.pitch};
            shortest = (std::min)(shortest, length);
            longest = (std::max)(longest, length);
            check(heard.gap >= length && heard.gap < length + kLift + 0.1,
                  name + ": sample of " + std::to_string(length) + " s, next blow-off after " +
                      std::to_string(heard.gap) + " s");
        }
    }
    check(shortest < 0.6 && longest > 1.3,
          "turbo: samples of " + std::to_string(shortest) + " to " + std::to_string(longest) + " s");
}
