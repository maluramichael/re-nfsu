// What the player's car does to its springs and what it drives past: landing, bottoming out, tunnels, lamp posts,
// pillars and the wind. Logic without a device, the reflection of a tunnel offline on the mixer. The mix of all of them
// is audio_race_mix in test_race_mix.cpp.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "assets/track_data.h"
#include "audio/engine_sound.h"
#include "audio/passing_objects.h"
#include "audio/suspension_sounds.h"
#include "audio/tunnel.h"
#include "audio/tunnel_rush.h"
#include "audio/wind_noise.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;
using nfsu::test::plain_impact;
using nfsu::test::plain_wind;

namespace {

constexpr float kDt = 1.0f / 60.0f;
// Volumes of the original times the level in our mixer.
constexpr float kLanding = 0.7f * 29500 / 32767, kBottomOut = 0.7f * 25000 / 32767;
using Kind = SoundSphere::Kind;

RaceSoundInput driving(float speed, const Vec3& position = {}) {
    RaceSoundInput in;
    in.speed = speed;
    in.velocity = {speed, 0, 0};
    in.position = position;
    in.ear = position - Vec3{6, 0, 0};
    for (size_t k = 0; k < in.wheels.size(); ++k) {
        in.wheels[k].grounded = true;
        in.wheels[k].front = k < 2;
        in.wheels[k].compression = 1;
    }
    return in;
}

template <class Sound>
std::vector<SoundCommand> step(Sound& sound, const RaceSoundInput& in) {
    std::vector<SoundCommand> out;
    sound.update(in, kDt, out);
    return out;
}

// Along x, y to the side.
struct Way {
    float speed = 0, from = 0, to = 0;
    float y = 0;
};
template <class Sound>
std::vector<SoundCommand> drive(Sound& sound, const Way& way) {
    std::vector<SoundCommand> all;
    const int frames = static_cast<int>(std::ceil((way.to - way.from) / (way.speed * kDt)));
    for (int k = 0; k < frames; ++k) {
        const float x = way.from + static_cast<float>(k) * way.speed * kDt;
        for (const SoundCommand& c : step(sound, driving(way.speed, {x, way.y, 0}))) all.push_back(c);
    }
    return all;
}

std::vector<SoundCommand> played(const std::vector<SoundCommand>& all) {
    std::vector<SoundCommand> out;
    std::copy_if(all.begin(), all.end(), std::back_inserter(out),
                 [](const SoundCommand& c) { return c.op == SoundOp::Once; });
    return out;
}

enum class Axles { None, Rear, Both };
RaceSoundInput wheels(Axles down, float compression = 1) {
    RaceSoundInput in = driving(30);
    for (WheelSound& w : in.wheels) {
        w.grounded = down == Axles::Both || (down == Axles::Rear && !w.front);
        w.compression = compression;
    }
    return in;
}

std::vector<SoundCommand> jump(SuspensionSounds& sounds, int frames, const RaceSoundInput& landing) {
    for (int k = 0; k < frames; ++k) step(sounds, wheels(Axles::None));
    return played(step(sounds, landing));
}

TrackZone tunnel_zone(float z_limit = 0) {
    TrackZone z;
    z.type = ZoneTunnel;
    z.z_limit = z_limit;
    z.max_x = 100;
    z.max_y = 10;
    z.polygon = {{0, 0, 0}, {100, 0, 0}, {100, 10, 0}, {0, 10, 0}};
    z.tail[0] = 1;
    return z;
}

enum class Place { Outside, Tunnel, TunnelWithoutRush };
RaceSoundInput tunnel(float speed, Place place) {
    RaceSoundInput in = driving(speed);
    in.tunnel = {place != Place::Outside, place != Place::TunnelWithoutRush, 0.5f};
    return in;
}

}  // namespace

NFSU_TEST(audio_landing) {
    SuspensionSounds sounds(plain_impact(), 1);
    std::vector<SoundCommand> c = jump(sounds, 12, wheels(Axles::Both));
    check(c.size() == 1 && c[0].sample.bank == Bank::Impact && c[0].sample.slot == 42, "0.2 s in the air: it lands");
    check(std::fabs(c.at(0).volume - kLanding) < 0.001f, "springs fully pressed: full volume");
    check(played(step(sounds, wheels(Axles::Both))).empty(), "and only once");
    check(jump(sounds, 5, wheels(Axles::Both)).empty(), "less than 0.1 s in the air: nothing");
    check(jump(sounds, 12, wheels(Axles::Rear)).empty(), "rear wheels first: not yet");
    c = played(step(sounds, wheels(Axles::Both, 0)));
    check(c.size() == 1 && std::fabs(c[0].volume - 0.4f * kLanding) < 0.005f, "soft landing: 40 % of the strength");
}

NFSU_TEST(audio_bottom_out) {
    SuspensionSounds sounds(plain_impact(), 1);
    RaceSoundInput in = driving(30);
    in.bottom_out_from = 1;
    in.bottom_out_full = 2;
    in.bottom_out_total = 50;
    check(played(step(sounds, in)).empty(), "what was summed before the first frame is no hit");
    in.bottom_out_total += 0.9f;
    check(played(step(sounds, in)).empty(), "below the limit of the ground: nothing");
    in.bottom_out_total += 1.5f;
    std::vector<SoundCommand> c = played(step(sounds, in));
    check(c.size() == 1 && c[0].sample.bank == Bank::Impact && c[0].sample.slot >= 30 && c[0].sample.slot <= 32 &&
              std::fabs(c[0].volume - 0.5f * kBottomOut) < 0.005f,
          "halfway to the upper limit: half the strength");
    check(played(step(sounds, in)).empty(), "no new impulse: no new sound");
    in.bottom_out_total += 5;
    in.wheels[0].grounded = in.wheels[1].grounded = false;
    check(played(step(sounds, in)).empty(), "two wheels on the ground are too few");
}

NFSU_TEST(audio_tunnel_place) {
    const std::vector<TrackZone> zones = {tunnel_zone(5)};
    TunnelPlace p = find_tunnel(zones, {50, 8, 0}, {1, 0, 0});
    check(p.inside && p.rush && std::fabs(p.left_share - 0.2f) < 0.001f, "2 of 10 m to the left wall");
    p = find_tunnel(zones, {50, 8, 0}, {-1, 0, 0});
    check(std::fabs(p.left_share - 0.8f) < 0.001f, "looking back: the other way round");
    check(!find_tunnel(zones, {50, 12, 0}, {1, 0, 0}).inside, "beside the tunnel");
    check(!find_tunnel(zones, {50, 8, 6}, {1, 0, 0}).inside, "on the road above it");
    TrackZone other = tunnel_zone();
    other.type = ZoneReset;
    check(!find_tunnel({other}, {50, 8, 0}, {1, 0, 0}).inside, "another kind of zone");
}

NFSU_TEST(audio_tunnel_rush) {
    TunnelRush rush;
    check(step(rush, tunnel(30, Place::Outside)).empty(), "outside: silent");
    std::vector<SoundCommand> c = played(step(rush, tunnel(30, Place::Tunnel)));
    check(c.size() == 1 && c[0].sample.bank == Bank::Street && c[0].sample.slot == 12, "way in");
    check(played(step(rush, tunnel(30, Place::Tunnel))).empty(), "inside: no second one");
    c = played(step(rush, tunnel(30, Place::Outside)));
    check(c.size() == 1 && c[0].sample.slot == 13, "way out");
    TunnelRush slow;
    check(played(step(slow, tunnel(19, Place::Tunnel))).empty(), "below 45 mph: nothing");
    TunnelRush plain;
    check(played(step(plain, tunnel(30, Place::TunnelWithoutRush))).empty(), "a tunnel without the mark: nothing");
    TunnelRush sliding;
    RaceSoundInput in = tunnel(30, Place::Tunnel);
    in.forward = {0, 1, 0};
    check(played(step(sliding, in)).empty(), "sideways: nothing");
}

NFSU_TEST(audio_passing_objects) {
    const std::vector<SoundSphere> spheres = {{Kind::LampPost, 3, {100, 5, 0}, 12},
                                              {Kind::Pillar, 3, {200, -5, 0}, 12},
                                              {Kind::Intersection, 3, {300, 0, 0}, 22}};
    PassingObjects objects(spheres, 1);
    std::vector<SoundCommand> all = drive(objects, {40, 0, 150});
    std::vector<SoundCommand> c = played(all);
    check(c.size() == 1 && c[0].sample.bank == Bank::Street && c[0].sample.slot >= 1 && c[0].sample.slot <= 5,
          "lamp post: one of five samples, once");
    check(c.at(0).pan < 0 && std::fabs(c[0].pitch - 0.8f) < 0.001f, "it stands on the left; 40 m/s: 0.8 of the pitch");
    const float loud = c[0].volume;
    const auto farthest = std::min_element(all.begin(), all.end(),
                                           [](const SoundCommand& a, const SoundCommand& b) { return a.pan < b.pan; });
    check(farthest->pan < -0.95f, "and moves to the side while the car passes");
    c = played(drive(objects, {40, 150, 400}));
    check(c.size() == 1 && c[0].sample.slot == 9 && c[0].pan > 0, "pillar on the right; a crossing is no object");

    PassingObjects slower(spheres, 1), slow(spheres, 1), aside(spheres, 1);
    c = played(drive(slower, {25, 0, 150}));
    check(c.size() == 1 && c[0].volume < loud, "slower: quieter");
    check(drive(slow, {15, 0, 400}).empty(), "below 18 m/s: silent");
    check(drive(aside, {40, 0, 400, 30}).empty(), "30 m beside them: nothing");
}

NFSU_TEST(audio_wind_noise) {
    WindNoise wind({{Kind::Intersection, 3, {200, 0, 0}, 22}, {Kind::Intersection, 3, {600, 0, 0}, 12}}, plain_wind(),
                   1);
    std::vector<SoundCommand> c = step(wind, driving(30));
    check(c.size() == 2 && c[0].op == SoundOp::Start && c[0].pan < -0.5f && c[1].pan > 0.5f, "one loop on each side");
    const float slow = c[0].volume, fast = step(wind, driving(55))[0].volume;
    check(slow > 0.01f && fast > 3 * slow, "it grows with the speed");
    RaceSoundInput hood = driving(55);
    hood.hood = true;
    check(step(wind, hood)[0].volume > 2.5f * fast, "louder from the hood camera");

    drive(wind, {50, 0, 170});
    check(!wind.sweeping(), "before the crossing it goes along");
    const float before = step(wind, driving(50, {170, 0, 0}))[0].pan;
    std::vector<SoundCommand> all = drive(wind, {50, 170, 200});
    check(wind.sweeping() && std::fabs(all.back().pan - before) > 0.02f, "at the crossing it stays behind");
    drive(wind, {50, 200, 400});
    check(!wind.sweeping(), "and catches up with the car");
    drive(wind, {50, 400, 600});
    check(!wind.sweeping(), "a sphere below 14 m is no crossing");
    WindNoise slower({{Kind::Intersection, 3, {200, 0, 0}, 22}}, plain_wind(), 1);
    drive(slower, {18, 0, 200});
    check(!slower.sweeping(), "below 18.8 m/s nothing sweeps");
    WindNoise silent({}, nullptr, 1);
    check(step(silent, driving(50)).empty(), "without the program of its bank: silent");
}

NFSU_TEST(audio_places_paused) {
    RaceSounds sounds({}, 1, {{Kind::LampPost, 3, {15, 5, 0}, 12}});
    sounds.update(driving(40), kDt);
    RaceSoundInput in = driving(40, {5, 0, 0});
    const std::vector<SoundCommand> c = sounds.update(in, kDt);
    check(played(c).size() == 1, "a lamp post");
    in.paused = true;
    const std::vector<SoundCommand> paused = sounds.update(in, kDt);
    const bool silent = std::all_of(paused.begin(), paused.end(),
                                    [](const SoundCommand& s) { return s.op == SoundOp::Set && s.volume == 0; });
    const auto lamp = [](const SoundCommand& s) { return s.channel == LoopChannel::Lamp1; };
    check(silent && std::any_of(paused.begin(), paused.end(), lamp), "pause: it falls silent too");
    in.paused = false;
    const std::vector<SoundCommand> on = sounds.update(in, kDt);
    const auto again = std::find_if(on.begin(), on.end(), lamp);
    check(again != on.end() && again->op == SoundOp::Set && again->volume > 0, "afterwards it goes on");
}

// Places of the real tracks, as the reader finds them.
NFSU_TEST_DATA(audio_places_on_track) {
    const TrackData track = load_track_data(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    const auto count = [&](Kind kind) {
        return std::count_if(track.sound_spheres.begin(), track.sound_spheres.end(),
                             [&](const SoundSphere& s) { return s.kind == kind; });
    };
    check(count(Kind::LampPost) == 266 && count(Kind::Pillar) == 17 && count(Kind::Intersection) == 70,
          "1001: 266 lamp posts, 17 pillars, 70 crossings");
    check(app::sound_spheres(track, SoundSphere::Direction::Forwards).size() == 353 &&
              app::sound_spheres(track, SoundSphere::Direction::Backwards).size() == 353,
          "1001: all of them in both directions");

    const TrackData tunnels = load_track_data(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1004.lzc")));
    const auto inside = std::count_if(tunnels.nodes.begin(), tunnels.nodes.end(), [&](const RouteNode& n) {
        const TunnelPlace place = find_tunnel(tunnels.zones, {n.x, n.y, 0}, {1, 0, 0});
        return place.inside && place.rush;
    });
    check(inside > 0 && inside < static_cast<std::ptrdiff_t>(tunnels.nodes.size()) / 4,
          "1004: " + std::to_string(inside) + " nodes of the route in tunnels that rush");
}

// The bridge of the game: compression, the limits of the ground and the tunnel reach the sounds.
NFSU_TEST_DATA(audio_places_from_race) {
    constexpr size_t kFrames = 90 * 60;
    RaceSetup setup;
    setup.track_id = 1004;
    setup.autodrive = true;
    RaceSimulation sim(game_dir, setup);
    PassingObjects objects(app::sound_spheres(sim.track(), SoundSphere::Direction::Forwards), 1);
    size_t passed = 0, tunnel_frames = 0;
    bool springs = true, limits = false;
    for (size_t k = 0; k < kFrames; ++k) {
        sim.update(kDt);
        RaceSoundInput in;
        app::fill_sound_input(in, sim, 0);
        EngineFrame engines;
        app::fill_engine_frame(engines, sim, {}, EngineView::Outside);
        engines.look = sim.racer(0).vehicle->forward();
        engines.ear = sim.racer(0).vehicle->position() - engines.look * 6;
        app::fill_sound_scene(in, sim, engines, {});
        app::fill_tunnel(in, engines, sim.track().zones);
        for (const WheelSound& w : in.wheels) springs = springs && w.compression >= 0 && w.compression <= 1;
        limits = limits || (in.bottom_out_from == 1 && in.bottom_out_full == 2);
        tunnel_frames += engines.tunnel.inside;
        passed += played(step(objects, in)).size();
    }
    check(springs && limits, "race: springs within 0..1, asphalt from 1 to 2");
    check(passed > 5, "race: " + std::to_string(passed) + " lamp posts and pillars in 90 s");
    check(tunnel_frames > 0 && tunnel_frames < kFrames / 2,
          "race: " + std::to_string(tunnel_frames) + " frames in a tunnel");
}

NFSU_TEST_DATA(audio_tunnel_reflection) {
    Mixer mixer(44100);
    EngineCar car;
    car.info.engine_volume = 24500;
    car.info.exhaust_volume = 32767;
    EngineSounds engines(mixer, game_dir, {car});
    EngineFrame frame;
    frame.cars.resize(1);
    frame.cars[0].drive = {6000, 100, 1, 3, 1.5f};
    frame.ear = {-6, 0, 2};
    std::vector<int16_t> pcm(2 * 735);
    double left = 0, right = 0;
    const auto second = [&] {
        left = right = 0;
        for (int k = 0; k < 60; ++k) {
            engines.update(frame, kDt);
            mixer.render(pcm.data(), pcm.size() / 2);
            for (size_t i = 0; i < pcm.size(); i += 2) {
                left += double(pcm[i]) * pcm[i];
                right += double(pcm[i + 1]) * pcm[i + 1];
            }
        }
        return std::sqrt(left + right);
    };
    second();
    const double open = second();
    const size_t voices = mixer.voice_count();
    frame.tunnel = {true, false, 0.1f};
    second();
    const double inside = second();
    check(engines.reflecting() && mixer.voice_count() > voices && inside > 1.05 * open,
          "in a tunnel the exhaust sounds a second time");
    check(left > 1.05 * right, "nearer to the left wall: more from the left");
    frame.paused = true;
    second();
    check(second() == 0, "pause: silent");
    frame.paused = false;
    frame.tunnel = {};
    second();
    check(!engines.reflecting() && mixer.voice_count() == voices, "outside it ends at once");
}
