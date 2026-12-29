// The road noise (engine/audio/road_noise.h): which loop and which transition a surface makes, how loud and high it is,
// and what the two programs in the bank of the player's copy do with it.
#include <algorithm>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "audio/road_noise.h"
#include "audio/sound_patch.h"
#include "check.h"
#include "core/file.h"
#include "sound_input.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;
using nfsu::test::on_road;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kMph = 1 / 2.237f;  // m/s

RoadNoise plain_road_noise() {
    return RoadNoise({nfsu::test::plain_road({1, 2, 3, 4}), nfsu::test::plain_road({5, 6, 7, 8, 9, 10, 11, 12})}, 1);
}

std::vector<SoundCommand> roll(RoadNoise& road, const RaceSoundInput& in) {
    std::vector<SoundCommand> out;
    road.update(in, kDt, out);
    return out;
}

int count(const std::vector<SoundCommand>& all, SoundOp op, int first_slot, int last_slot) {
    return static_cast<int>(std::count_if(all.begin(), all.end(), [&](const SoundCommand& c) {
        return c.op == op && c.sample.slot >= first_slot && c.sample.slot <= last_slot;
    }));
}

// Without the transitions that still sound.
std::vector<SoundCommand> loops_of(std::vector<SoundCommand> all) {
    all.erase(std::remove_if(all.begin(), all.end(),
                             [](const SoundCommand& c) {
                                 return c.channel == LoopChannel::RoadEdge1 || c.channel == LoopChannel::RoadEdge2;
                             }),
              all.end());
    return all;
}

float loudest(const std::vector<SoundCommand>& all) {
    float v = 0;
    for (const SoundCommand& c : all) v = (std::max)(v, c.volume);
    return v;
}

// The loop of one side after a frame.
enum class CarSide { Left, Right };
SoundCommand side_of(const RaceSoundInput& in, CarSide side) {
    RoadNoise road = plain_road_noise();
    for (const SoundCommand& c : roll(road, in))
        if (c.op == SoundOp::Start && (c.pan < 0) == (side == CarSide::Left)) return c;
    return {};
}

bool near_to(float value, float wanted) {
    return std::fabs(value - wanted) < 0.002f;
}

struct Call {
    int index = 0, mode = 0, dirt = 0;
};

PatchState started(const std::shared_ptr<const SoundPatch>& patch, const Call& call) {
    PatchState s(patch);
    s.set(RoadParam::Sample, call.index);
    s.set(RoadParam::Volume, 20000);
    s.set(RoadParam::Pitch, kPatchPitchUnit);
    s.set(RoadParam::Mode, call.mode);
    s.set(RoadParam::Dirt, call.dirt);
    return s;
}

// The places that are heard within so many seconds.
std::set<int> places(PatchState& s, double seconds) {
    std::set<int> heard;
    for (int i = 0; i < static_cast<int>(std::lround(seconds * 100)); ++i) {
        s.tick(kPatchTickMs);
        for (const PatchVoice& v : s.voices())
            if (v.on && v.volume > 0) heard.insert(v.slot);
    }
    return heard;
}

std::string text(const std::set<int>& all) {
    std::string out;
    for (const int k : all) out += std::to_string(k) + " ";
    return out;
}

std::shared_ptr<const SoundPatch> load(const std::string& game_dir, size_t nth) {
    return SoundPatch::load(path_join(game_dir, "Sound/IG_GLOBAL/ROADNOISE_00_MB.abk"), "FX_ROADNOISE", nth);
}

}  // namespace

NFSU_TEST(audio_road_noise) {
    RoadNoise road = plain_road_noise();
    std::vector<SoundCommand> c = roll(road, on_road(30, 1, 1));
    check(
        count(c, SoundOp::Start, 10, 10) == 1 && count(c, SoundOp::Start, 11, 11) == 1 && c[0].pan < 0 && c[1].pan > 0,
        "asphalt: one loop left, another right");
    check(c[0].volume > 0.1f && c[0].volume < 0.3f, "asphalt: quiet");
    RaceSoundInput hood = on_road(30, 1, 1);
    hood.hood = true;
    check(loudest(roll(road, hood)) < 0.3f * c[0].volume, "hood camera: quieter");

    c = roll(road, on_road(30, 11, 1));
    check(count(c, SoundOp::Once, 1, 1) == 1 && count(c, SoundOp::Start, 7, 7) == 1, "left wheels onto a grate");
    check(count(c, SoundOp::Stop, 10, 10) == 1, "the loop of the asphalt ends");
    check(loops_of(roll(road, on_road(30, 11, 1))).size() == 2, "the same surface: loops only");
    c = roll(road, on_road(30, 1, 14));
    check(count(c, SoundOp::Once, 2, 2) == 1 && count(c, SoundOp::Once, 3, 4) == 1, "off the grate, right onto 14");
    c = roll(road, on_road(30, 11, 14));
    c = roll(road, on_road(30, 14, 14));
    check(count(c, SoundOp::Once, 2, 2) == 1 && count(c, SoundOp::Once, 3, 4) == 0, "off the grate comes first");

    RaceSoundInput air = on_road(30, 1, 1);
    for (WheelSound& w : air.wheels) w.grounded = false;
    c = loops_of(roll(road, air));
    check(count(c, SoundOp::Stop, 1, 16) == 2 && loudest(c) == 0, "in the air: silent");
    check(loudest(loops_of(roll(road, on_road(0, 1, 1)))) == 0, "at rest: silent");
    check(road_noise_level(26.8f) > road_noise_level(10) && road_noise_level(80) < road_noise_level(44.7f),
          "loudest near 100 mph");
}

// A running transition gets quieter as the camera moves away, its direction stays.
NFSU_TEST(audio_road_edge_distance) {
    RoadNoise road = plain_road_noise();
    roll(road, on_road(30, 1, 1));
    RaceSoundInput in = on_road(30, 11, 1);
    // The command of the transition in a frame, volume -1 without one.
    const auto edge = [&] {
        SoundCommand last;
        last.volume = -1;
        for (const SoundCommand& c : roll(road, in))
            if (c.channel == LoopChannel::RoadEdge1) last = c;
        return last;
    };
    const SoundCommand near_by = edge();
    check(near_by.volume > 0.1f, "transition: heard beside the car");
    in.ear.x -= 40;
    const SoundCommand away = edge();
    check(away.op == SoundOp::Set && away.volume > 0 && away.volume < 0.6f * near_by.volume,
          "transition: quieter 40 m behind");
    check(away.pan == near_by.pan && away.pitch == near_by.pitch, "transition: direction and pitch stay");
    in.ear.x -= 100;
    check(edge().volume == 0, "transition: silent far away");
}

NFSU_TEST(audio_road_noise_surface) {
    RoadNoise road = plain_road_noise();
    roll(road, on_road(30, 1, 1));
    RaceSoundInput in = on_road(30, 11, 1);
    in.wheels[2].surface = 1;
    check(count(roll(road, in), SoundOp::Once, 1, 4) == 0, "one wheel on the grate: nothing changes");
    in.wheels[2].surface = 11;
    check(count(roll(road, in), SoundOp::Once, 1, 1) == 1, "both wheels of the side: it changes");
    std::vector<SoundCommand> c;
    road.mute(c);
    check(loops_of(c).size() == 2 && loudest(c) == 0, "silent in a pause");
    RoadNoise none({}, 1);
    check(roll(none, on_road(30, 1, 1)).empty() && roll(none, on_road(30, 11, 1)).empty(),
          "silent without the programs of the bank");
}

// 60 mph on surface 11, whose loop has the volume 28000.
NFSU_TEST(audio_road_noise_levels) {
    constexpr float kLoop = 28000 / 32768.f, kFull = 32767;
    RaceSoundInput in = on_road(60 * kMph, 11, 11);
    check(near_to(side_of(in, CarSide::Left).volume, 28000 * kLoop / kFull), "left: volume by the speed");
    check(near_to(side_of(in, CarSide::Right).volume, 28000 * 1.1f * kLoop / kFull),
          "right: a tenth louder, as the original");
    check(near_to(side_of(in, CarSide::Left).pitch, 3300 / 4096.f), "pitch by the speed");
    for (WheelSound& w : in.wheels) w.grip_use = 0.5f;
    check(near_to(side_of(in, CarSide::Left).volume, 28000 * 1.05f * kLoop / kFull), "left: louder by the grip in use");
    check(near_to(side_of(in, CarSide::Left).pitch, 3300 * 1.075f / 4096), "higher by the grip in use");
    in.wheels[0].slip_long = 6;
    in.wheels[2].slip_side = 8;
    check(near_to(side_of(in, CarSide::Left).pitch, 3300 * 1.1f * 1.075f / 4096), "higher by the slip of both wheels");
    check(near_to(side_of(in, CarSide::Right).pitch, 3300 * 1.075f / 4096), "not by that of the other side");
    in.wheels[0].slip_long = 500;
    check(near_to(side_of(in, CarSide::Left).volume, 32000 * kLoop / kFull), "the volume has a limit");
    in.speed = 200;
    check(near_to(side_of(in, CarSide::Left).pitch, 4500 * 1.2f * 1.075f / 4096), "so has the pitch by the speed");
    for (WheelSound& w : in.wheels) w.grip_use = 1;
    check(near_to(side_of(in, CarSide::Left).pitch, 6000 / 4096.f), "and the pitch at all");
}

NFSU_TEST(audio_road_release) {
    PatchState s(nfsu::test::plain_road({5}));
    s.set(RoadParam::Volume, 20000);
    s.advance(1);
    check(!s.ended() && s.voices().front().on, "road: it plays while it is held");
    s.release();
    s.tick(kPatchTickMs);
    check(s.ended(), "road: it ends when it is let go");
}

// The first program plays the transitions, the second the loops. The other one ends at once, and the loop lets the
// places 13 to 16 sound with it on a dirt road.
NFSU_TEST_DATA(audio_road_samples) {
    const auto single = load(game_dir, 0), loops = load(game_dir, 1);
    check(single->voice_count() == 1 && loops->voice_count() == 3, "road: voices of the two programs");
    bool third = false;
    try {
        load(game_dir, 2);
    } catch (const std::exception&) {
        third = true;
    }
    check(third, "road: there is no third program");

    for (int index = 0; index < 4; ++index) {
        PatchState s = started(single, {index, 1});
        const std::set<int> heard = places(s, 0.3);
        check(heard == std::set<int>{index + 1} && !s.ended(), "road: single sound " + text(heard));
        places(s, 3);
        check(s.ended() && !s.voices().front().on, "road: it ends with its sample");
    }
    for (int index = 0; index < 8; ++index) {
        PatchState s = started(loops, {index, 0});
        const std::set<int> heard = places(s, 4);
        check(heard == std::set<int>{index + 5} && !s.ended(), "road: loop " + text(heard));
        s.release();
        const std::set<int> after = places(s, 0.1);
        check(after == heard && !s.ended(), "road: a loop that is let go fades out");
        places(s, 0.3);
        check(s.ended(), "road: and ends");
    }
    PatchState loop_as_single = started(single, {0, 0}), single_as_loop = started(loops, {0, 1});
    places(loop_as_single, 0.05);
    places(single_as_loop, 0.3);
    check(loop_as_single.ended() && single_as_loop.ended(), "road: the program of the other mode ends at once");
}

// Asphalt, grate, cobbles, the last two within 70 ms: the loop of the asphalt goes on fading out under the newer ones.
NFSU_TEST_DATA(audio_road_quick_changes) {
    RoadNoise road({load(game_dir, 0), load(game_dir, 1)}, 1);
    for (int i = 0; i < 30; ++i) roll(road, on_road(30, 1, 1));
    for (int i = 0; i < 4; ++i) roll(road, on_road(30, 11, 1));
    check(count(roll(road, on_road(30, 2, 1)), SoundOp::Set, 10, 10) == 1, "road: the first loop still fades out");
    int stopped = 0;
    for (int i = 0; i < 20; ++i) stopped += count(roll(road, on_road(30, 2, 1)), SoundOp::Stop, 10, 10);
    check(stopped == 1, "road: and ends after its fade");
}

NFSU_TEST_DATA(audio_road_dirt) {
    const auto loops = load(game_dir, 1);
    PatchState road = started(loops, {0, 0, 0}), dirt = started(loops, {0, 0, 1});
    const std::set<int> plain = places(road, 8), stones = places(dirt, 8);
    check(plain == std::set<int>{5}, "road: without dirt " + text(plain));
    check(stones.count(5) == 1 && stones.size() > 2 && *stones.rbegin() > 12, "road: on dirt also " + text(stones));
    // The stones do not stop after their first samples.
    int silent = 0, longest = 0;
    for (int i = 0; i < 1000; ++i) {
        dirt.tick(kPatchTickMs);
        const auto& voices = dirt.voices();
        const bool heard =
            std::any_of(voices.begin(), voices.end(), [](const PatchVoice& v) { return v.on && v.once; });
        silent = heard ? 0 : silent + 1;
        longest = (std::max)(longest, silent);
    }
    check(longest < 100, "road: stones go on, longest gap " + std::to_string(longest * 10) + " ms");
}
