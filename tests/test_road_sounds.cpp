// Road, turbo, exhaust, traffic and city: which sound plays when. Logic without a device, the ambience offline on the
// mixer. The mix of all of them is audio_race_mix in test_race_audio.cpp.
#include <algorithm>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "assets/car_parts.h"
#include "audio/ambience.h"
#include "audio/game_sounds.h"
#include "audio/race_sounds.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

RaceSoundInput on_road(float speed, int left, int right) {
    RaceSoundInput in;
    in.speed = speed;
    in.velocity = {speed, 0, 0};
    for (size_t k = 0; k < in.wheels.size(); ++k) {
        in.wheels[k].grounded = true;
        in.wheels[k].left = k % 2 == 0;
        in.wheels[k].front = k < 2;
        in.wheels[k].surface = k % 2 == 0 ? left : right;
    }
    return in;
}

template <class Sound>
std::vector<SoundCommand> run(Sound& sound, const RaceSoundInput& in, double seconds) {
    std::vector<SoundCommand> out;
    for (int k = 0; k < static_cast<int>(std::lround(seconds / kDt)); ++k) sound.update(in, kDt, out);
    return out;
}

std::vector<SoundCommand> roll(RoadNoise& road, const RaceSoundInput& in) {
    std::vector<SoundCommand> out;
    road.update(in, out);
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

RaceSoundInput driving(float rpm, float throttle) {
    RaceSoundInput in;
    in.rpm = rpm;
    in.rpm_share = rpm / 10000;
    in.throttle = throttle;
    in.load = throttle * 100;
    return in;
}

// The player drives along x at 40 m/s, one car at (ahead, side) with the given speed along x.
RaceSoundInput meeting(float ahead, float side, float speed) {
    RaceSoundInput in = on_road(40, 1, 1);
    in.traffic = {{{ahead, side, 0}, {speed, 0, 0}, false}};
    return in;
}

StreamBoundary square(int16_t id, float x) {
    StreamBoundary b;
    b.id = id;
    b.xy = {x, 0, x + 100, 0, x + 100, 100, x, 100};
    return b;
}

}  // namespace

NFSU_TEST(audio_road_noise) {
    RoadNoise road(1);
    std::vector<SoundCommand> c = roll(road, on_road(30, 1, 1));
    check(
        count(c, SoundOp::Start, 10, 10) == 1 && count(c, SoundOp::Start, 11, 11) == 1 && c[0].pan < 0 && c[1].pan > 0,
        "asphalt: one loop left, another right");
    check(c[0].volume > 0.1f && c[0].volume < 0.3f, "asphalt: quiet");
    RaceSoundInput hood = on_road(30, 1, 1);
    hood.hood = true;
    check(loudest(roll(road, hood)) < 0.3f * c[0].volume, "hood camera: quieter");

    c = roll(road, on_road(30, 11, 1));
    check(count(c, SoundOp::Shot, 1, 1) == 1 && count(c, SoundOp::Start, 7, 7) == 1, "left wheels onto a grate");
    check(roll(road, on_road(30, 11, 1)).size() == 2, "the same surface: loops only");
    c = roll(road, on_road(30, 1, 14));
    check(count(c, SoundOp::Shot, 2, 2) == 1 && count(c, SoundOp::Shot, 3, 4) == 1, "off the grate, right onto 14");

    RaceSoundInput air = on_road(30, 1, 1);
    for (WheelSound& w : air.wheels) w.grounded = false;
    check(count(roll(road, air), SoundOp::Stop, 1, 16) == 2, "in the air: silent");
    check(loudest(roll(road, on_road(0, 1, 1))) == 0, "at rest: silent");
    check(road_noise_level(26.8f) > road_noise_level(10) && road_noise_level(80) < road_noise_level(44.7f),
          "loudest near 100 mph");
}

NFSU_TEST(audio_turbo) {
    const TurboSoundInfo info{20000, 30000, 40};
    TurboSound none(info, 0, 1);
    check(run(none, driving(7000, 1), 2).empty(), "without a turbo: nothing");

    TurboSound turbo(info, 0.1f, 1);
    std::vector<SoundCommand> c = run(turbo, driving(7000, 1), 2);
    check(count(c, SoundOp::Start, 1, 1) == 1 && count(c, SoundOp::Shot, 2, 4) == 0, "throttle: the whistle starts");
    check(std::fabs(loudest(c) - 20000 / 32767.f) < 0.01f, "at full pressure as loud as the record says");
    check(c.front().volume < 0.2f, "and it rises");
    c = run(turbo, driving(7000, 1), 3);
    check(c.back().volume < 0.7f * loudest(c) + 0.2f && c.back().volume < 0.65f * 20000 / 32767.f,
          "after a while at the limit it gets quieter");
    c = run(turbo, driving(7000, 0), 1);
    check(count(c, SoundOp::Shot, 3, 4) == 1 && count(c, SoundOp::Shot, 2, 2) == 0,
          "throttle closed at full pressure: one hard blow-off");
    check(count(c, SoundOp::Stop, 1, 1) == count(c, SoundOp::Start, 1, 1) + 1, "and the whistle ends");
    check(count(run(turbo, driving(7000, 0), 3), SoundOp::Shot, 2, 4) == 0, "and no second one");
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

NFSU_TEST(audio_exhaust_pops) {
    ExhaustPops pops(0, 1);
    check(run(pops, driving(8000, 1), 5).empty(), "on the throttle: none");
    const std::vector<SoundCommand> c = run(pops, driving(8000, 0), 20);
    check(c.size() >= 10 && c.size() <= 60 && count(c, SoundOp::Shot, 1, 5) == static_cast<int>(c.size()),
          "off the throttle: pops, " + std::to_string(c.size()));
    std::set<int> slots;
    for (const SoundCommand& s : c) slots.insert(s.sample.slot);
    check(slots.size() == 5, "the five samples take turns");
    check(run(pops, driving(1800, 0), 5).empty(), "low engine speed: none");
    ExhaustPops tuned(2, 1);
    check(loudest(run(tuned, driving(9000, 0), 20)) > loudest(c), "a tuned engine pops louder");
}

NFSU_TEST(audio_traffic_rush) {
    TrafficSounds street(1);
    const std::vector<SoundCommand> c = run(street, meeting(2, 3, -20), 1);
    check(count(c, SoundOp::Shot, 1, 3) == 1 && c[0].pan < 0, "a car close by on the left: one rush from there");
    check(count(run(street, meeting(2, 3, -20), 2.5f), SoundOp::Shot, 1, 3) == 1, "the same car again after 3 s");
    TrafficSounds other(1);
    check(count(run(other, meeting(2, 3, 30), 1), SoundOp::Shot, 1, 3) == 0, "hardly faster than it: none");
    check(count(run(other, meeting(12, 3, -20), 1), SoundOp::Shot, 1, 3) == 0, "too far away: none");
}

NFSU_TEST(audio_traffic_horn) {
    bool in_time = true, ends = true;
    for (uint32_t seed = 1; seed <= 20; ++seed) {
        TrafficSounds street(seed);
        // A chance of 30 % every 3 s, certain once 5 s went by without a horn; at most 4.15 s long.
        const std::vector<SoundCommand> first = run(street, meeting(25, 0, -15), 6.1);
        const std::vector<SoundCommand> after = run(street, meeting(25, 0, -15), 4.3);
        in_time = in_time && count(first, SoundOp::Start, 6, 7) >= 1;
        ends = ends && count(first, SoundOp::Stop, 6, 7) + count(after, SoundOp::Stop, 6, 7) >= 1;
    }
    check(in_time, "oncoming: a horn after 6 s at the latest");
    check(ends, "and it ends");
    TrafficSounds truck(1);
    RaceSoundInput big = meeting(25, 0, -15);
    big.traffic[0].large = true;
    check(count(run(truck, big, 6.1), SoundOp::Start, 8, 8) >= 1, "a truck has the low horn");
    TrafficSounds quiet(1);
    check(run(quiet, meeting(25, 0, 15), 5).empty(), "the same way: no horn");
    check(run(quiet, meeting(40, 0, -15), 5).empty(), "too far away: no horn");
    RaceSoundInput slow = meeting(25, 0, -15);
    slow.velocity = {20, 0, 0};
    check(run(quiet, slow, 5).empty(), "a slow player: no horn");
}

NFSU_TEST(audio_ambience_table) {
    const AmbienceTable& t = original_ambience_table();
    int streams = 0;
    for (const int n : t.sizes) streams += n;
    check(t.sizes.size() == 31 && t.volumes.size() == 31 && streams == 320, "31 groups with the 320 stereo streams");
    check(t.noise_volumes.size() == 22 && t.noises.size() == 39, "22 groups of single noises at 39 parts");
    bool in_range = true;
    for (const auto& [key, row] : t.rows)
        for (const int g : row) in_range = in_range && g >= -1 && g < 31;
    for (const auto& [part, noise] : t.noises)
        for (const int g : noise.group) in_range = in_range && g >= 0 && g < 22;
    check(in_range, "every group exists");
    check(city_part(203) == CityPart{'B', 3} && city_part(1301) == CityPart{'M', 1}, "part of a boundary polygon");
    check(t.set_of(1001) == 1 && t.set_of(1104) == 13 && t.group(1, {'A', 3}, CityCover::Open) == 18,
          "group of a part");
    check(t.group(1, {'K', 2}, CityCover::Tunnel) == 29 && t.group(1, {'A', 3}, CityCover::Tunnel) == 18,
          "tunnels with a sound of their own");
    check(t.group(1, {'C', 1}, CityCover::Open) == -1, "a part the track does not pass");
    const AmbienceFade slow = ambience_fade(0, AmbienceEdge::Part), fast = ambience_fade(100, AmbienceEdge::Part);
    check(slow.rise == 1.5f && slow.hold == 9 && fast.rise < slow.rise && fast.hold < slow.hold, "fades");
}

NFSU_TEST_DATA(audio_ambience_changes) {
    Mixer mixer(24000);
    const AmbienceTrack track{1001, {square(103, 0), square(201, 100), square(106, 200)}, {}};
    const AmbienceBanks banks{std::make_shared<StreamBank>(ambience_stereo_path(game_dir)),
                              std::make_shared<StreamBank>(ambience_mono_path(game_dir))};
    check(banks.stereo->count() == 320 && banks.mono->count() == 102, "stream banks");
    Ambience city(mixer, banks, original_ambience_table(), track, 1);
    std::vector<int16_t> pcm(size_t{2} * 400);
    double heard = 0;
    RaceSoundInput in;
    const auto drive = [&](float x, double seconds) {
        in.position = in.ear = {x, 50, 0};
        heard = 0;
        for (int k = 0; k < static_cast<int>(std::lround(seconds / kDt)); ++k) {
            city.update(in, kDt);
            mixer.render(pcm.data(), 400);
            for (const int16_t s : pcm) heard += std::abs(static_cast<int>(s));
        }
    };
    drive(50, 3);
    check(city.part() == CityPart{'A', 3} && city.group() == 18 && mixer.voice_count() == 1 && heard > 0,
          "A3: group 18");
    drive(150, 3);
    check(city.group() == 6 && mixer.voice_count() == 3 && city.noise_group() == 13, "B1: both fade, one single noise");
    drive(150, 12);
    check(city.group() == 6, "B1 goes on");
    in.paused = true;
    drive(150, 1);
    drive(150, 1);
    check(heard == 0, "pause: silent");
    in.paused = false;
    drive(500, 1);
    check(city.group() == 6 && heard > 0, "outside of all parts the last one goes on");
    // False alarm with the shared_ptr of MSVC: both banks belong to `banks`, the run with AddressSanitizer is clean.
    // NOLINTNEXTLINE(clang-analyzer-cplusplus.NewDeleteLeaks)
}

// The parts of the tracks of the game: a race around the city has a background almost everywhere.
NFSU_TEST_DATA(audio_ambience_on_track) {
    for (const int id : {1001, 1104}) {
        RaceSetup setup;
        setup.track_id = id;
        const RaceSimulation sim(game_dir, setup);
        const std::string file = "Tracks/TRACKB" + std::to_string(id) + ".lzc";
        const TrackStream stream = load_track_stream(ChunkFile::load(path_join(game_dir, file)), id);
        const AmbienceTrack track = ambience_track(id, stream, sim.track().zones);
        const AmbienceTable& table = original_ambience_table();
        const Route& route = sim.race().route();
        int with = 0;
        std::set<int> groups;
        for (int k = 0; k < 200; ++k) {
            const Vec3 p = route.at(route.length() * static_cast<float>(k) / 200).point;
            const int b = stream.find_boundary(p.x, p.y);
            const int g =
                b < 0 ? -1 : table.group(table.set_of(id), city_part(stream.boundaries[size_t(b)].id), CityCover::Open);
            with += g >= 0;
            if (g >= 0) groups.insert(g);
        }
        check(with > 180 && groups.size() >= 3, std::to_string(id) + ": " + std::to_string(with) + " of 200 places, " +
                                                    std::to_string(groups.size()) + " groups, " +
                                                    std::to_string(track.tunnels.size()) + " tunnels");
    }
}
