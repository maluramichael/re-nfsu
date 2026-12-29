// The plane beside track 1004 (assets/plane.h, game/plane.h) and its sound (audio/special_streams.h).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "audio/game_sounds.h"
#include "audio/special_streams.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDt = RaceSimulation::kStep;
constexpr int kPlaneTrack = 1004;

RaceSetup setup_of(int track, DriveMode mode = DriveMode::Street) {
    RaceSetup s;
    s.track_id = track;
    s.laps = 2;
    s.mode = mode;
    return s;
}

PlaneData plane_of(const std::string& game_dir, int track) {
    const ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(track) + ".lzc"));
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/InGameB.lzc"));
    return load_plane(trackb, find_plane(trackb).value(), ingameb);
}

Vec3 place(const Mat4& frame) {
    return {frame.m[3][0], frame.m[3][1], frame.m[3][2]};
}

float apart(const Vec3& a, const Vec3& b) {
    return std::sqrt(dot(a - b, a - b));
}

void run(RaceSimulation& sim, double seconds) {
    for (int i = 0; i < int(std::lround(seconds / kDt)); ++i) sim.update(kDt);
}

// Puts the player on the road, metres along the route away from the point nearest to the trigger, standing.
void put_near(RaceSimulation& sim, const ObjectTrigger& trigger, float metres) {
    const Route& route = sim.race().route();
    const RouteSample at = route.at(route.project(trigger.centre).distance + metres);
    Vec3 p = at.point;
    check(sim.collision().ground_height_at(p.x, p.y, p.z), "there is a road");
    sim.racer(0).vehicle->glide(p + Vec3{0, 0, 0.6f}, std::atan2(at.tangent.y, at.tangent.x), 0);
}

// The special streams of one race, and how often the one of the plane has started.
struct Listener {
    explicit Listener(const std::string& game_dir)
        : sounds(mixer, std::make_shared<audio::StreamBank>(audio::special_stream_path(game_dir)), 1) {}

    void hear(const audio::RaceSoundInput& in) {
        const audio::SpecialStreams::Voices before = sounds.voices();
        sounds.update(in);
        for (size_t v = 0; v < before.size(); ++v) {
            const auto& now = sounds.voices()[v];
            if (!now || (before[v] && before[v]->voice == now->voice)) continue;
            if (now->group == audio::SpecialGroup::Plane) ++planes;
        }
    }
    void play_out(double seconds) {
        std::vector<int16_t> out(size_t(44100 * seconds) * 2);
        mixer.render(out.data(), out.size() / 2);
    }

    audio::Mixer mixer;
    audio::SpecialStreams sounds;
    int planes = 0;
};

}  // namespace

NFSU_TEST_DATA(plane_data) {
    const PlaneData plane = plane_of(game_dir, kPlaneTrack);
    check(plane.way.clip.frames == 198 && plane.way.frames_per_second == 30, "198 frames, 30 per second");
    check(plane.triggers.size() == 1 && plane.triggers[0].directions == 3, "one place starts it, in both directions");
    const Vec3 start = place(plane.way.place(5)), end = place(plane.way.place(139));
    check(end.x - start.x > 350 && end.z - start.z > 20, "it flies 350 m along x and climbs");
    check(plane_of(game_dir, 1001).triggers.empty(), "1001 has the plane, but nothing starts it");
    const ChunkFile drag = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1201.lzc"));
    check(!find_plane(drag), "none on 1201");
}

NFSU_TEST_DATA(plane_flies_once) {
    const Fpu24 fpu;
    const PlaneData data = plane_of(game_dir, kPlaneTrack);
    RaceSimulation sim(game_dir, setup_of(kPlaneTrack));
    const Vec3 rest = place(data.way.place(0));
    run(sim, 6);
    check(!sim.plane()->started() && apart(place(sim.plane()->frame()), rest) < 0.01f, "at rest while nobody is near");

    put_near(sim, data.triggers[0], -data.triggers[0].radius - 30);
    run(sim, 1);
    check(!sim.plane()->started(), "30 m before the sphere it still stands");
    put_near(sim, data.triggers[0], 0);
    sim.update(kDt);
    check(sim.plane()->started(), "inside the sphere it starts");
    run(sim, 2);
    // 121 steps of 1/60 s are frame 60.5.
    check(apart(place(sim.plane()->frame()), place(data.way.place(60.5))) < 0.1f, "after two seconds in frame 60");
    run(sim, 6);
    const Vec3 end = place(data.way.place(data.way.last_frame()));
    check(apart(place(sim.plane()->frame()), end) < 0.01f, "at the end of the clip it stops");
    put_near(sim, data.triggers[0], 0);
    run(sim, 1);
    check(apart(place(sim.plane()->frame()), end) < 0.01f, "a second visit does not start it again");
}

NFSU_TEST_DATA(plane_stands_without_trigger) {
    const Fpu24 fpu;
    const PlaneData data = plane_of(game_dir, kPlaneTrack);
    RaceSimulation sim(game_dir, setup_of(1001));
    put_near(sim, data.triggers[0], 0);
    run(sim, 2);
    check(sim.plane() && !sim.plane()->started() && !app::plane_heard(sim), "1001: it stands and is not heard");
    const RaceSimulation drag(game_dir, setup_of(1201, DriveMode::Drag));
    check(!drag.plane() && !app::plane_heard(drag), "1201: no plane");
}

NFSU_TEST_DATA(plane_sound_in_a_race) {
    const Fpu24 fpu;
    const PlaneData data = plane_of(game_dir, kPlaneTrack);
    RaceSimulation sim(game_dir, setup_of(kPlaneTrack));
    Listener listener(game_dir);
    audio::RaceSoundInput in;
    const auto listen = [&](double seconds) {
        for (int i = 0; i < int(std::lround(seconds / kDt)); ++i) {
            sim.update(kDt);
            app::fill_sound_input(in, sim);
            in.ear = sim.racer(0).vehicle->position();
            listener.hear(in);
        }
    };
    listen(1);
    check(in.plane && listener.planes == 0, "silent at the start line");
    put_near(sim, data.triggers[0], 0);
    listen(2);
    check(sim.plane()->started() && listener.planes == 1, "one recording as the plane flies");
}

NFSU_TEST_DATA(plane_sound_once_in_reach) {
    Listener listener(game_dir);
    audio::RaceSoundInput in;
    listener.hear(in);
    check(listener.planes == 0, "no plane, no sound");
    in.plane = Vec3{160, 0, 0};
    listener.hear(in);
    check(listener.planes == 0, "160 m away it is not started yet");
    in.plane = Vec3{140, 0, 0};
    for (int i = 0; i < 10; ++i) listener.hear(in);
    check(listener.planes == 1, "within 150 m it plays once");
    in.plane = Vec3{160, 0, 0};
    listener.hear(in);
    in.plane = Vec3{140, 0, 0};
    listener.hear(in);
    check(listener.planes == 1, "back in reach while it still plays: not again");
    listener.play_out(20);
    listener.hear(in);
    check(listener.planes == 1, "ended while in reach: not again");
    in.plane = Vec3{160, 0, 0};
    listener.hear(in);
    in.plane = Vec3{140, 0, 0};
    listener.hear(in);
    check(listener.planes == 2, "after it was out of reach it plays again");
}

NFSU_TEST_DATA(plane_sound_volume) {
    using namespace nfsu::audio;
    const auto streams = std::make_shared<StreamBank>(special_stream_path(game_dir));
    Mixer mixer, expected;
    SpecialStreams sound(mixer, streams, 1);
    RaceSoundInput in;
    in.look = {1, 0, 0};
    in.plane = Vec3{70, 0, 0};
    sound.update(in);
    constexpr float kGroup = 23169.0f / 32767.0f;  // 0x6f6fa8
    expected.play(std::make_unique<StreamSource>(streams, 12, false), kGroup);
    constexpr size_t kFrames = 44100 * 5;
    std::vector<int16_t> heard(kFrames * 2), wanted(kFrames * 2);
    mixer.render(heard.data(), kFrames);
    expected.render(wanted.data(), kFrames);
    int loudest = 0, most_apart = 0;
    for (size_t i = 0; i < heard.size(); ++i) {
        loudest = (std::max)(loudest, std::abs(int{wanted[i]}));
        most_apart = (std::max)(most_apart, std::abs(heard[i] - wanted[i]));
    }
    check(loudest > 500 && most_apart <= 2, "70 m ahead: the full volume of the group, loudest " +
                                                std::to_string(loudest) + ", apart " + std::to_string(most_apart));
}
