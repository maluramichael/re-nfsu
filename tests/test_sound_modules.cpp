// The programs in the banks of the wind and the hits (engine/audio/sound_patch.h): what single nodes do, on made-up
// modules, and which samples sound at which speed and strength, from the player's own files.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio/sound_patch.h"
#include "check.h"
#include "core/file.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;
using nfsu::test::SoundModule;

namespace {

std::string bank_path(const std::string& game_dir, const char* file) {
    return path_join(game_dir, std::string("Sound/IG_GLOBAL/") + file);
}

// Runs one node on its own; its result comes out as the volume of a voice. The parameters 0..3 can be wired to it.
class NodeRun {
public:
    NodeRun(uint32_t number, const std::vector<int32_t>& cells, const std::vector<uint32_t>& inputs = {})
        : state_(build(number, cells, inputs), 7) {}
    int tick(float ms = 10) {
        state_.tick(ms);
        return state_.voices()[0].volume;
    }
    NodeRun& set(int param, int value) {
        state_.set(param, value);
        return *this;
    }

private:
    static std::shared_ptr<const SoundPatch> build(uint32_t number, const std::vector<int32_t>& cells,
                                                   const std::vector<uint32_t>& inputs) {
        SoundModule m;
        const uint32_t params = m.params(4);
        const uint32_t node = params + 4 * 4;
        for (size_t i = 0; i < inputs.size(); ++i) m.wire(params + 4 * uint32_t(i), node + inputs[i]);
        m.node(number, cells);
        m.store(node + uint32_t(cells.size()) * 4 + 0x30);
        m.voice({1});
        return m.patch();
    }

    PatchState state_;
};

// Mean volume of the samples 1 to 3 while the car keeps its speed, both sides at full volume.
std::array<double, 4> wind_samples(const std::shared_ptr<const SoundPatch>& patch, float speed) {
    constexpr int kTicks = 1000, kFadeIn = 100;
    PatchState s(patch);
    s.set(WindParam::LeftVolume, kPatchFullVolume);
    s.set(WindParam::RightVolume, kPatchFullVolume);
    s.set(WindParam::Speed, static_cast<int>(1040 * speed / 58));
    std::array<double, 4> mean{};
    for (int i = 0; i < kFadeIn + kTicks; ++i) {
        s.tick(kPatchTickMs);
        for (const PatchVoice& v : s.voices())
            if (i >= kFadeIn && v.on) mean.at(size_t(v.slot)) += v.volume / 2.0 / kTicks;
    }
    return mean;
}

std::string text(const std::array<double, 4>& v) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f, %.0f, %.0f", v[1], v[2], v[3]);
    return buf;
}

PatchVoice hit(const std::shared_ptr<const SoundPatch>& patch, int sample, int strength, uint32_t seed = 1) {
    PatchState s(patch, seed);
    s.set(ImpactParam::Volume, kPatchFullVolume);
    s.set(ImpactParam::Pitch, kPatchPitchUnit);
    s.set(ImpactParam::Sample, sample);
    s.set(ImpactParam::Strength, strength);
    s.tick(kPatchTickMs);
    return s.voices().at(0);
}

// Cuts the file at many places. Every cut is refused with an exception or still has the whole module.
void check_cuts(const std::string& path, const char* sound_class) {
    const std::vector<uint8_t> good = read_file(path);
    const size_t module_end = 0x1000;
    int refused = 0, tried = 0;
    for (size_t size = 0; size < module_end && size < good.size(); size += 61) {
        ++tried;
        try {
            SoundPatch::parse(std::vector<uint8_t>(good.begin(), good.begin() + std::ptrdiff_t(size)), "cut",
                              sound_class);
        } catch (const std::runtime_error&) {
            ++refused;
        }
    }
    check(refused == tried, std::string(sound_class) + ": " + std::to_string(refused) + " of " + std::to_string(tried) +
                                " cut files refused");
}

bool refuses(const std::vector<uint8_t>& file, const char* sound_class = "") {
    try {
        SoundPatch::parse(file, "changed", sound_class);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

}  // namespace

NFSU_TEST(audio_patch_nodes) {
    NodeRun counter(6, {2, 4, 4, 0xff, 1, -1});
    check(counter.tick() == 3 && counter.tick() == 2 && counter.tick() == 4, "counter: down and round");
    check(NodeRun(6, {2, 4, 4, 0xff, 1, 3}).tick() == 3, "counter: a value from outside counts instead");

    NodeRun random(7, {100, 10, 5, 0}, {0xc});
    check(random.tick() == 5, "random: keeps the last value without a trigger");
    std::set<int> seen;
    random.set(0, 1);
    for (int i = 0; i < 200; ++i) seen.insert(random.tick());
    check(seen.size() == 10 && *seen.begin() == 100 && *seen.rbegin() == 109, "random: every value of the range");

    NodeRun trigger(10, {1, 1, 0, 0, 0, 0}, {0x14});
    check(trigger.tick() == 0 && trigger.set(0, 1).tick() == 1 && trigger.tick() == 0, "trigger: fires once");
    check(trigger.set(0, 0).tick() == 0 && trigger.set(0, 1).tick() == 1, "trigger: and again when it was armed");

    // Two values, 300 and 400, with their triggers behind them.
    NodeRun latch(12, {0x20010, 200, 300, 400, 0, 0}, {0x10, 0x14});
    check(latch.tick() == 200, "latch: its first value");
    check(latch.set(1, 1).tick() == 400 && latch.set(1, 0).tick() == 400, "latch: takes a value and keeps it");
    check(latch.set(0, 1).set(1, 1).tick() == 300, "latch: the first trigger counts");

    check(NodeRun(21, {3, 0x3f000000, 4, 5, 6}).tick() == 60, "product of three times a half");
    check(NodeRun(22, {3, 10, 20, 30}).tick() == 60, "sum of three");

    NodeRun wave(28, {1, 0, 40, 9});
    std::array<int, 8> levels{};
    for (int& level : levels) level = wave.tick();
    check(levels == std::array<int, 8>{0, 0, 9, 9, 0, 0, 9, 9}, "wave: off and on for half of its length");
}

NFSU_TEST(audio_patch_waves) {
    const auto four = [](int kind) {
        NodeRun wave(28, {kind, 0, 40, 100});
        std::array<int, 4> levels{};
        for (int& level : levels) level = wave.tick();
        return levels;
    };
    check(four(0) == std::array<int, 4>{0, 100, 0, 0}, "wave: sine, below 0 there is no volume");
    check(four(2) == std::array<int, 4>{0, 25, 50, 75}, "wave: saw");
    check(four(3) == std::array<int, 4>{0, 50, 100, 50}, "wave: triangle");
}

// Six values of one byte, 10 to 15, and 100 on top of each.
NFSU_TEST(audio_patch_shuffle) {
    constexpr int kValues = 6;
    NodeRun shuffle(8, {0x1000000 | 1 << 16 | 0x18, 100, kValues << 16, 77, 0x0d0c0b0a, 0x0f0e, 0}, {0x18});
    check(shuffle.tick() == 77, "shuffle: keeps the last value without a trigger");
    shuffle.set(0, 1);
    bool complete = true, repeated = false;
    int last = 0;
    for (int round = 0; round < 50; ++round) {
        std::set<int> seen;
        for (int i = 0; i < kValues; ++i) {
            const int value = shuffle.tick();
            repeated = repeated || value == last;
            last = value;
            seen.insert(value);
        }
        complete = complete && seen.size() == kValues && *seen.begin() == 110 && *seen.rbegin() == 115;
    }
    check(complete, "shuffle: every value once per round");
    check(!repeated, "shuffle: never the same twice in a row");
}

NFSU_TEST(audio_patch_times) {
    NodeRun timer(11, {-0x40800000, 0, 0, 20}, {8});  // -1, it does not run
    check(timer.tick() == 0, "timer: silent before its start");
    timer.set(0, 1).tick();
    timer.set(0, 0);
    const std::array<int, 4> fired{timer.tick(), timer.tick(), timer.tick(), timer.tick()};
    check(fired == std::array<int, 4>{0, 1, 0, 0}, "timer: once after its time");

    // A ring of four values, the input and the time behind it.
    NodeRun delay(16, {4 << 16 | 0x1c, 0, 0, 0, 0, 0, 0, 0, 20}, {0x1c});
    std::array<int, 5> late{};
    for (size_t i = 0; i < late.size(); ++i) late[i] = delay.set(0, int(i) + 1).tick();
    check(late == std::array<int, 5>{0, 0, 1, 2, 3}, "delay: the input of 20 ms ago");
}

NFSU_TEST(audio_patch_any_and_cap) {
    NodeRun any(13, {2, 0, 0}, {4, 8});
    check(any.tick() == 0 && any.set(1, 5).tick() == 1, "any of: one input is enough");
    check(NodeRun(30, {2, 50, 10, 20}).tick() == 30 && NodeRun(30, {2, 25, 10, 20}).tick() == 25,
          "capped sum: up to its limit");
}

NFSU_TEST(audio_patch_arithmetic) {
    const auto result = [](void (*change)(SoundModule&, uint32_t)) {
        SoundModule m;
        const uint32_t params = m.params(2);
        change(m, params + 4);
        m.store(params + 2 * 4 + 0x30);
        m.voice({1});
        PatchState s(m.patch());
        s.set(0, 30);
        s.set(1, 7);
        s.tick(10);
        return s.voices()[0].volume;
    };
    check(result([](SoundModule& m, uint32_t cell) { m.multiply(cell); }) == 210, "instructions: product");
    check(result([](SoundModule& m, uint32_t cell) { m.limit(cell, SoundModule::Limit::Greater); }) == 30,
          "instructions: the greater");
    check(result([](SoundModule& m, uint32_t cell) { m.limit(cell, SoundModule::Limit::Lesser); }) == 7,
          "instructions: the lesser");
}

NFSU_TEST(audio_patch_first_parameter) {
    SoundModule m;
    const uint32_t voice = m.params(2) + 2 * 4;
    m.store(voice + 0x30);  // the node of the parameters hands out the first one
    m.voice({1});
    PatchState s(m.patch());
    s.set(0, 1234);
    s.set(1, 99);
    s.tick(10);
    check(s.voices()[0].volume == 1234, "parameters: the first one is the result of their node");
}

NFSU_TEST(audio_patch_flag) {
    SoundModule m;
    const uint32_t params = m.params(1), voice = params + 4;
    m.wire(params, voice + 0x30);
    m.clear_flag(params);
    m.voice({5});
    PatchState s(m.patch());
    s.set(0, 0x101);
    s.tick(10);
    const int first = s.voices()[0].volume;
    s.tick(10);
    check(first == 0x101 && s.voices()[0].volume == 0x100 && s.voices()[0].slot == 5, "flag: one byte, for one run");
}

NFSU_TEST(audio_patch_refused) {
    SoundModule good;
    good.params(1);
    good.voice({1});
    check(!refuses(good.file("A"), "A") && refuses(good.file("A"), "B"), "a class the bank does not have");
    check(refuses(good.file("AB"), "A"), "the start of a name is not the name");

    const auto with_node = [](uint32_t number, const std::vector<int32_t>& cells) {
        SoundModule m;
        m.params(1);
        m.voice({1});
        m.node(number, cells);
        return m.file("A");
    };
    check(refuses(with_node(9, {0, 0, 0, 0, 0})), "unknown node");
    check(refuses(with_node(22, {200, 0, 0})), "sum of more cells than there are");
    check(refuses(with_node(12, {0x1000c, 0, 0})), "trigger behind the last cell");
    check(refuses(with_node(28, {4, 0, 40, 9})), "unknown wave");
    check(refuses(with_node(8, {0x30010, 0, 4 << 16, 0, 0, 0, 0})), "shuffle of values of three bytes");
    check(refuses(with_node(8, {0x10010, 0, 200 << 16, 0, 0, 0})), "shuffle of more values than there are");
    check(refuses(with_node(16, {0x40010, 0, 0, 0, 0, 0})), "delay longer than its ring");
    check(!refuses(with_node(28, {4, 0, 0, 0})), "unknown wave without height");
}

// Banks whose programs no sound uses yet.
NFSU_TEST_DATA(audio_patch_other_banks) {
    const std::array<const char*, 2> banks[] = {{"IG_GLOBAL/SCRAPE_MB.abk", "SCRAPE_WORLD"},
                                                {"IG_GLOBAL/ROADNOISE_00_MB.abk", "FX_ROADNOISE"},
                                                {"TURBO/TURBO_00_MB.abk", "FX_TURBO_01"},
                                                {"TURBO/TURBO_01_MB.abk", "FX_TURBO_01"},
                                                {"TURBO/TURBO_02_MB.abk", "FX_TURBO_01"}};
    for (const auto& [file, sound_class] : banks) {
        PatchState s(SoundPatch::load(path_join(game_dir, std::string("Sound/") + file), sound_class));
        s.advance(1);
        check(!s.voices().empty(), std::string(file) + ": its program runs");
    }
}

// Which samples of the wind sound at which speed. The limits come from the three curves of the player's file.
NFSU_TEST_DATA(audio_wind_samples) {
    const auto patch = SoundPatch::load(bank_path(game_dir, "WIND_00_MB.abk"), "FX_WIND");
    check(patch->voice_count() == 6, "wind: three samples on two sides");
    const auto calm = wind_samples(patch, 10), slow = wind_samples(patch, 20), fast = wind_samples(patch, 40),
               full = wind_samples(patch, 57.95f);
    check(calm[1] > 0 && calm[2] == 0 && calm[3] == 0, "wind: 10 m/s only sample 1, " + text(calm));
    check(slow[1] > slow[2] && slow[2] > 0 && slow[3] == 0, "wind: 20 m/s sample 1 with some of 2, " + text(slow));
    check(fast[1] == 0 && fast[2] > fast[3] && fast[3] > 0, "wind: 40 m/s sample 2 with some of 3, " + text(fast));
    check(full[1] == 0 && full[2] == 0 && full[3] > 0, "wind: 58 m/s only sample 3, " + text(full));
}

NFSU_TEST_DATA(audio_wind_gusts) {
    PatchState s(SoundPatch::load(bank_path(game_dir, "WIND_00_MB.abk"), "FX_WIND"));
    s.set(WindParam::LeftVolume, kPatchFullVolume);
    s.set(WindParam::RightVolume, kPatchFullVolume / 2);
    s.set(WindParam::LeftAzimuth, 0xc000);
    s.set(WindParam::RightAzimuth, 0x4000);
    s.set(WindParam::Speed, 200);
    s.advance(1);
    int low = kPatchFullVolume, high = 0;
    bool sides = true;
    for (int i = 0; i < 1000; ++i) {
        s.advance(0.01f);
        for (const PatchVoice& v : s.voices()) {
            if (!v.on) continue;
            const bool left = v.azimuth == 0xc000;
            sides = sides && (left || v.azimuth == 0x4000) && (left || v.volume <= kPatchFullVolume / 2);
            if (left) low = (std::min)(low, v.volume), high = (std::max)(high, v.volume);
        }
    }
    check(sides, "wind: each side has its volume and direction");
    check(low < 0.6 * kPatchFullVolume && high > 0.85 * kPatchFullVolume,
          "wind: swells and fades between " + std::to_string(low) + " and " + std::to_string(high));
    const auto pitch = [&](int speed) {
        s.set(WindParam::Speed, speed);
        s.advance(2);
        return s.voices()[0].pitch;
    };
    const int slow = pitch(36), fast = pitch(1039);
    check(slow < kPatchPitchUnit && fast > 1.3 * slow,
          "wind: higher with the speed, " + std::to_string(slow) + " to " + std::to_string(fast));
}

NFSU_TEST_DATA(audio_impact_strength) {
    const std::string path = bank_path(game_dir, "IMPACT_MB.abk");
    const auto world = SoundPatch::load(path, "IMPACT_WORLD"), smokable = SoundPatch::load(path, "IMPACT_SMOKABLE");
    check(hit(world, 12, 127).slot == 42 && hit(world, 0, 127).slot == 30 && hit(world, 2, 127).slot == 32,
          "hits on the world: landing at place 42, bottoming out at 30 to 32");
    check(hit(smokable, 0, 127).slot == 1 && hit(smokable, 28, 127).slot == 29, "hits on street props: places 1 to 29");

    int last = -1;
    bool louder = true;
    for (int strength = 0; strength <= 127; ++strength) {
        const int volume = hit(world, 12, strength).volume;
        louder = louder && volume >= last;
        last = volume;
    }
    const int soft = hit(world, 12, 51).volume;
    check(louder && last > 0.95 * kPatchFullVolume, "the harder the louder, up to " + std::to_string(last));
    check(soft > 0.5 * kPatchFullVolume && soft < 0.7 * kPatchFullVolume,
          "40 % of the strength is more than 40 % of the volume: " + std::to_string(soft));

    int low = 0xffff, high = 0;
    for (uint32_t seed = 1; seed <= 300; ++seed) {
        const int pitch = hit(world, 12, 127, seed).pitch;
        low = (std::min)(low, pitch), high = (std::max)(high, pitch);
    }
    check(high > low + 200 && high <= low + 300,
          "pitch: a little different each time, " + std::to_string(low) + " to " + std::to_string(high));
    check(hit(world, 12, 10).pitch > hit(world, 12, 127).pitch, "pitch: a hard hit is lower");
}

NFSU_TEST_DATA(audio_wind_and_impact_damaged) {
    check_cuts(bank_path(game_dir, "WIND_00_MB.abk"), "FX_WIND");
    check_cuts(bank_path(game_dir, "IMPACT_MB.abk"), "IMPACT_WORLD");
}
