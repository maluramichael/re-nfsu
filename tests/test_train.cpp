// The train on 14th and Vine Construction (assets/train.h, game/train.h).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "assets/train.h"
#include "audio/game_sounds.h"
#include "audio/race_mix.h"
#include "audio/special_streams.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = RaceSimulation::kStep;
constexpr int kTrainTrack = 1201;
constexpr float kFrom = 1400;  // m along the route, before the place that starts the train
constexpr float kPast = 1705;  // m, behind the crossing and before the finish
constexpr float kFast = 66;    // m/s, usual there

RaceSetup train_setup(int track = kTrainTrack) {
    RaceSetup s;
    s.track_id = track;
    s.laps = 1;
    s.mode = DriveMode::Drag;
    return s;
}

ChunkFile track_file(const std::string& game_dir, int track) {
    return ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(track) + ".lzc"));
}

struct Passage {
    bool started = false, past = false;
    int retired = 0;
    float impulse = 0;
};

// The player alone, rolling at full gas in the lane next to lateral.
Passage pass_crossing(const std::string& game_dir, float lateral) {
    RaceSimulation sim(game_dir, train_setup());
    while (sim.race().state() != RaceState::Running) sim.update(kDt);
    for (int i = 0; i < 60; ++i) sim.update(kDt);  // the start puts the first gear in
    const Route& route = sim.race().route();
    const RouteSample from = route.at(kFrom, sim.drag()->lanes().nearest(kFrom, lateral));
    Vehicle& car = *sim.racer(0).vehicle;
    car.glide(from.point + Vec3{0, 0, 0.6f}, std::atan2(from.tangent.y, from.tangent.x), kFast, true);
    Passage out;
    for (int i = 0; i < 60 * 8 && !out.past && !out.retired; ++i) {
        VehicleControls c;
        c.throttle = 1;
        // One tap on the steering key moves the car by one lane.
        const float to_go = lateral - sim.drag()->car(0).lane;
        if (i % 20 < 5 && std::fabs(to_go) > 2) c.steer = to_go < 0 ? 1.0f : -1.0f;
        sim.set_player_controls(c);
        sim.update(kDt);
        out.started = sim.train()->started();
        out.retired = sim.race().racer(0).retired;
        out.past = route.project(car.position()).distance > kPast;
    }
    return out;
}

}  // namespace

NFSU_TEST_DATA(train_parts_and_way) {
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/InGameB.lzc"));
    for (const int track : {1201, 1206, 1210, 1214, 1301, 1302, 1303, 1304}) {
        const ChunkFile trackb = track_file(game_dir, track);
        const std::string name = std::to_string(track);
        if (!has_train(trackb)) {
            check(false, name + " has the train");
            continue;
        }
        const TrainData train = load_train(trackb, ingameb);
        check(train.parts.size() == 6 && train.parts[0].model != train.parts[1].model, name + ": engine and five cars");
        const size_t triggers = track == 1201 || track == 1210 ? 1 : 0;
        check(train.triggers.size() == triggers, name + ": places that start the train");
    }
    check(!has_train(track_file(game_dir, 1202)), "none on 1202");

    const TrainData train = load_train(track_file(game_dir, kTrainTrack), ingameb);
    check(train.way.clip.frames == 100 && std::fabs(train.way.frames_per_second - 9.6) < 0.01,
          "100 frames, 9.6 per second");
    // Read with the steps of a block taken from its start, the train would jerk forwards every eight frames.
    float slowest = 1e9f, fastest = 0;
    for (int frame = 1; frame < 98; ++frame) {
        const Mat4 a = train.way.place(frame), b = train.way.place(frame + 1);
        const float way = std::hypot(b.m[3][0] - a.m[3][0], b.m[3][1] - a.m[3][1]);
        slowest = (std::min)(slowest, way * 9.6f), fastest = (std::max)(fastest, way * 9.6f);
    }
    std::printf("     speed %.1f to %.1f m/s\n", slowest, fastest);
    check(slowest > 15 && fastest < 50, "the train drives smoothly");
}

NFSU_TEST_DATA(train_hits_player) {
    const Fpu24 fpu;
    // It comes from the right: who drives there meets it, the lane on the far left is through in time.
    const Passage hit = pass_crossing(game_dir, 4);
    check(hit.started && hit.retired == int(kDragTotaled), "right lane: hit and totaled");
    const Passage miss = pass_crossing(game_dir, -5);
    check(miss.started && miss.past && miss.retired == 0, "left lane: past in front of it, not totaled");
}

NFSU_TEST_DATA(train_waits_for_player) {
    const Fpu24 fpu;
    RaceSimulation sim(game_dir, train_setup());
    const Vec3 before = sim.train()->parts()[0].velocity;
    for (int i = 0; i < 60 * 10; ++i) sim.update(kDt);
    check(!sim.train()->started() && dot(before, before) == 0, "stands still while nobody comes near");
    std::vector<ObstacleForecast> seen;
    sim.train()->forecast(seen);
    check(seen.empty(), "and is no obstacle for the opponents");
    // Standing on the crossing starts it at once, and it drives through to the end of its way.
    Vehicle& car = *sim.racer(0).vehicle;
    const RouteSample spot = sim.race().route().at(1640);
    car.glide(spot.point + Vec3{0, 0, 0.6f}, std::atan2(spot.tangent.y, spot.tangent.x), 1);
    for (int i = 0; i < 30; ++i) sim.update(kDt);
    check(sim.train()->running(), "less than 50 m away it starts");
    for (int i = 0; i < 60 * 11; ++i) sim.update(kDt);
    check(sim.train()->started() && !sim.train()->running(), "stops at the end of its way");
}

NFSU_TEST_DATA(train_pushes_car_outside_drag) {
    const Fpu24 fpu;
    // 0x4663d0: a hit is a crash in every kind of race, only the drag race takes the car out.
    const RaceSimulation sim(game_dir, train_setup());
    Train train = *sim.train();
    Vehicle car = *sim.racer(0).vehicle;
    const RouteSample on_rails = sim.race().route().at(1668, -6);
    car.glide(on_rails.point + Vec3{0, 0, 0.6f}, std::atan2(on_rails.tangent.y, on_rails.tangent.x), 1);
    float most = 0;
    for (int i = 0; i < 60 * 6; ++i) {
        car.step({}, kDt);
        train.watch(car);
        train.step(kDt);
        most = (std::max)(most, train.collide(car));
    }
    const Vec3 moved = car.position() - on_rails.point;
    const float metres = std::hypot(moved.x, moved.y);
    std::printf("     impulse %.0f, pushed %.0f m\n", most, metres);
    check(most >= 30 && metres > 5, "the train pushes a standing car away");
}

NFSU_TEST_DATA(train_opponents_wait) {
    const Fpu24 fpu;
    // A share over many seeds, because every change of the driving moves who meets the train in a single race. Measured
    // over 690 races: 3 of 100 cars are out.
    constexpr uint32_t kSeeds = 30;
    constexpr int kMostOut = 12;  // of 120 cars
    int out = 0;
    bool started = true;
    for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
        RaceSetup setup = train_setup();
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        setup.autodrive = true;
        setup.seed = seed;
        setup.difficulty = int(seed - 1) % 3;
        setup.street_props = StreetPropsMode::Original;
        RaceSimulation sim(game_dir, setup);
        for (int i = 0; i < 60 * 90 && sim.race().state() != RaceState::Finished; ++i) sim.update(kDt);
        for (size_t i = 0; i < sim.racer_count(); ++i) out += sim.race().racer(i).retired != 0;
        started = started && sim.train()->started();
    }
    check(started, "the train starts in every race");
    check(out <= kMostOut, std::to_string(out) + " of " + std::to_string(4 * kSeeds) + " cars out");
}

NFSU_TEST_DATA(train_sound) {
    using namespace nfsu::audio;
    const auto streams = std::make_shared<StreamBank>(special_stream_path(game_dir));
    Mixer mixer;
    SpecialStreams sound(mixer, streams, 1);
    RaceSoundInput in;
    sound.update(in);
    check(mixer.voice_count() == 0, "silent before the train starts");
    in.train = Vec3{150, 0, 0};
    sound.update(in);
    check(mixer.voice_count() == 0, "150 m away it is not started yet");
    in.train = Vec3{90, 0, 0};
    sound.update(in);
    check(mixer.voice_count() == 1, "within 100 m it plays");
    in.train = Vec3{250, 0, 0};
    sound.update(in);
    check(mixer.voice_count() == 1, "and goes on when the train drives away");
}

NFSU_TEST_DATA(train_sound_volume) {
    using namespace nfsu::audio;
    const auto streams = std::make_shared<StreamBank>(special_stream_path(game_dir));
    Mixer mixer;
    RaceMix(MixState::Drag).apply(mixer);
    SpecialStreams sound(mixer, streams, 1);
    RaceSoundInput in;
    in.look = {1, 0, 0};
    in.train = Vec3{90, 0, 0};
    sound.update(in);
    // Half way between full at 80 m and silent at 300 m: (1 - sin 45) * cos 45 (0x52e26c). The group (0x6f6fa8) and
    // the class in a drag race (0x743db8) are at full level.
    in.train = Vec3{190, 0, 0};
    sound.update(in);
    constexpr float kHalfWay = 0.20711f;
    Mixer expected;
    expected.play(std::make_unique<StreamSource>(streams, 9, false), kHalfWay);
    constexpr size_t kFrames = 44100 * 5;
    std::vector<int16_t> heard(kFrames * 2), wanted(kFrames * 2);
    mixer.render(heard.data(), kFrames);
    expected.render(wanted.data(), kFrames);
    int loudest = 0, most_apart = 0;
    for (size_t i = 0; i < heard.size(); ++i) {
        loudest = (std::max)(loudest, std::abs(int{wanted[i]}));
        most_apart = (std::max)(most_apart, std::abs(heard[i] - wanted[i]));
    }
    check(loudest > 500 && most_apart <= 2, "190 m ahead: 0.207 of the recording, loudest " + std::to_string(loudest) +
                                                ", apart " + std::to_string(most_apart));
}
