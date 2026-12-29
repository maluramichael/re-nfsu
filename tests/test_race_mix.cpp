// 18 seconds of a race after a script, through the logic, the banks and the mixer: every sound with its trigger, the
// level of each section, clipping. Writes .local/audio/race_sounds.wav (never check it in).
#include "platform/os.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "audio/ambience.h"
#include "audio/engine_sound.h"
#include "audio/game_sounds.h"
#include "audio/mixer.h"
#include "audio/race_mix.h"
#include "audio/race_sounds.h"
#include "audio/sfx_player.h"
#include "audio/wav.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr int kRate = 44100;
constexpr int kFrame = kRate / 60;
constexpr int kSeconds = 18;

std::string str(double v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.3g", v);
    return buf;
}

double rms(const std::vector<int16_t>& s, double from, double to) {
    const size_t a = size_t(from * kRate) * 2, b = (std::min)(size_t(to * kRate) * 2, s.size());
    double sum = 0;
    for (size_t i = a; i < b; ++i) sum += double(s[i]) * s[i];
    return std::sqrt(sum / double(b - a));
}

// The player hits a wall (other = kWall) or a car.
WorldHitSound world_hit(int other, float impulse, HitPart part) {
    WorldHitSound hit;
    hit.other = other;
    hit.direction = {-1, 0, 0};
    hit.impulse = impulse;
    hit.part = part;
    hit.by_player = true;
    return hit;
}

// Start line, launch, shifting, nitrous, skid, wall, car.
void script_driving(RaceSoundInput& in, int frame, float t) {
    in.speed = t < 3 ? 0.0f : (std::min)(70.0f, (t - 3) * 14);
    in.race_time = (std::max)(0.0f, t - 3);
    in.velocity = {in.speed, 0, 0};
    if (frame == 60) in.countdown = 3;
    if (frame == 114) in.countdown = 2;
    if (frame == 168) in.countdown = 1;
    if (frame == 180) in.go = true;
    if (t >= 3 && t < 4) in.wheels[2].slip_long = in.wheels[3].slip_long = 7;
    in.shifting = t >= 5 && t < 5.2f;
    in.nitrous = t >= 6 && t < 7.5f;
    if (t >= 8 && t < 9) {
        for (WheelSound& w : in.wheels) w.grip_use = 1;
        in.velocity = Vec3{0.9f, -0.43f, 0} * in.speed;
    }
    if (frame == 570) in.world_hits.push_back(world_hit(WorldHitSound::kWall, 18, HitPart::End));
    if (frame > 570 && t < 10.5f) {
        in.world_hits.push_back(world_hit(WorldHitSound::kWall, 1, HitPart::Side));
        in.world_hits.back().sliding = 30;
    }
    if (frame == 630) in.world_hits.push_back(world_hit(1, 2, HitPart::Side));
}

// A jump, a hit on the bump stops, a street with a lamp post, a pillar and a crossing, a tunnel.
constexpr float kStreetY = 40;  // m, away from the place where the car stands the rest of the time
constexpr float kStreetFrom = 11, kStreetTo = 11.8f;
void script_places(RaceSoundInput& in, float t) {
    if (t >= 7.6f && t < 7.9f)
        for (WheelSound& w : in.wheels) w.grounded = false;
    in.bottom_out_from = 1;
    in.bottom_out_full = 2;
    in.bottom_out_total = t >= 8.5f ? 1.8f : 0.0f;
    if (t >= kStreetFrom && t < kStreetTo) in.position = in.ear = {(t - kStreetFrom) * in.speed - 30, kStreetY, 0};
    in.tunnel = {t >= 13.5f && t < 15.5f, true, 0.3f};
}

// One street prop of each sound after the other, every 0.25 s.
constexpr float kPropsFrom = 14, kPropEvery = 0.25f;
constexpr float kPropHitSpeed = 15;  // m/s, of the car and of the prop after the hit
constexpr std::array<const char*, kPropSounds> kPropKinds{
    "GARBAGE_BAG",    "TRAFFIC_CONE", "OIL_DRUM",   "SAW_HORSE", "SHOPPING_CART", "ROAD_SIGN_METAL",
    "ROAD_SIGN_WOOD", "TRASHCAN",     "WATER_DRUM", "WOODBOX",   "METAL_FENCE"};
void script_props(RaceSoundInput& in, int frame) {
    for (size_t k = 0; k < kPropKinds.size(); ++k) {
        if (frame != static_cast<int>(std::lround((kPropsFrom + kPropEvery * static_cast<float>(k)) * 60))) continue;
        in.prop_hits.push_back(
            {0, static_cast<int>(k), string_hash(kPropKinds[k]), in.position, kPropHitSpeed, true, kPropHitSpeed});
    }
}

std::vector<SoundSphere> street() {
    using Kind = SoundSphere::Kind;
    return {{Kind::LampPost, 3, {0, kStreetY + 8, 0}, 12},
            {Kind::Pillar, 3, {0, kStreetY - 8, 0}, 12},
            {Kind::Intersection, 3, {0, kStreetY, 0}, 22}};
}

// Engine speed and throttle, closed at high speed from 13 s on; a grate at 12 s; a car that comes towards the player.
RaceSoundInput script(int frame) {
    const float t = float(frame) * kDt;
    RaceSoundInput in;
    for (size_t k = 0; k < in.wheels.size(); ++k) {
        in.wheels[k].grounded = true;
        in.wheels[k].left = k % 2 == 0;
        in.wheels[k].front = k < 2;
        in.wheels[k].compression = 0.8f;
        in.wheels[k].surface = t >= 12 && t < 13 ? 11 : 1;
    }
    script_driving(in, frame, t);
    script_places(in, t);
    script_props(in, frame);
    in.throttle = t < 3 || t >= 13 ? 0.0f : 1.0f;
    in.load = in.throttle * 100;
    if (t < 3)
        in.rpm = 1000;
    else
        in.rpm = t < 12 ? 1000 + 9000 * std::fmod(t, 2.0f) / 2.0f : 8000;
    in.rpm_share = in.rpm / 10000;
    in.traffic = {{{(17.5f - t) * 85, 3, 0}, {-15, 0, 0}, false}};
    return in;
}

struct Played {
    double time;  // s
    SampleRef sample;
};

struct Mix {
    std::vector<int16_t> pcm;
    std::vector<Played> played;
    int missing = 0;  // samples that are not in their bank
    int city_group = -1;
    std::vector<float> wind_pan;   // of the left wind, per frame
    std::vector<bool> reflecting;  // per frame
};

RaceCarSound car_sound() {
    RaceCarSound car;
    car.car_index = 1;
    car.nitrous_level = 1;
    car.turbo_level = 3;
    return car;
}

RaceSoundCar turbo_car() {
    RaceSoundCar car;
    car.turbo.info = {20000, 28000, 40};
    car.turbo.peak = 0.1f;
    return car;
}

EngineCar engine_car() {
    EngineCar car;
    car.info.engine_volume = 24500;
    car.info.exhaust_volume = 32767;
    return car;
}

// The player stays in part A3 of the city.
AmbienceTrack one_part() {
    StreamBoundary part;
    part.id = 103;
    part.xy = {-10, -10, 10, -10, 10, 10, -10, 10};
    return {1001, {part}, {}};
}

void note(Mix& mix, SfxPlayer& sfx, const std::vector<SoundCommand>& commands, double time) {
    for (const SoundCommand& c : commands) {
        if (c.op == SoundOp::Set && c.channel >= LoopChannel::Wind1 && c.channel <= LoopChannel::Wind6)
            mix.wind_pan.back() = (std::min)(mix.wind_pan.back(), c.pan);
        if (c.op == SoundOp::Set || c.op == SoundOp::Stop) continue;
        mix.played.push_back({time, c.sample});
        if (!sfx.sample(c.sample)) ++mix.missing;
    }
}

Mix play_script(Mixer& mixer, const std::string& game_dir) {
    Mix mix;
    const BankPaths banks = race_sound_paths(game_dir, car_sound());
    SfxPlayer sfx(mixer, banks);
    RaceMix levels;
    levels.set_music_slider(kDefaultGroupVolume);  // as in the game
    RaceSounds sounds(turbo_car(), 1, street(), load_race_sound_rules(banks));
    EngineSounds engines(mixer, game_dir, {engine_car()});
    Ambience city(mixer, {std::make_shared<StreamBank>(ambience_stereo_path(game_dir)), nullptr},
                  original_ambience_table(), one_part(), 1);
    EngineFrame engine;
    engine.cars.resize(1);
    engine.cars[0].drive.gear = 2;
    engine.ear = {-6, 0, 2};
    for (int frame = 0; frame < kSeconds * 60; ++frame) {
        const RaceSoundInput in = script(frame);
        EngineDrive& drive = engine.cars[0].drive;
        drive.throttle = in.throttle;
        drive.torque = in.load;
        drive.rpm = in.rpm;
        engine.tunnel = in.tunnel;
        const std::vector<SoundCommand> commands = sounds.update(in, kDt);
        levels.update(in, kDt);
        levels.apply(mixer);
        mix.wind_pan.push_back(0);
        note(mix, sfx, commands, frame / 60.0);
        sfx.execute(commands);
        engines.update(engine, kDt);
        mix.reflecting.push_back(engines.reflecting());
        city.update(in, kDt);
        mix.pcm.resize(mix.pcm.size() + size_t{2} * kFrame);
        mixer.render(mix.pcm.data() + mix.pcm.size() - size_t{2} * kFrame, kFrame);
    }
    mix.city_group = city.group();
    return mix;
}

// Each sound of the road, the traffic, the car's springs and the places it passes, with what sets it off and when that
// happens.
struct Expected {
    const char* name;
    Bank bank;
    int first_slot, last_slot;
    float from, to;  // s
};
constexpr Expected kExpected[] = {
    {"tyres: wheelspin on the start", Bank::Skid, 1, 1, 3, 3.5f},
    {"tyres: the car slides", Bank::Skid, 4, 4, 8.1f, 9},
    {"road noise: wheels roll over asphalt", Bank::Road, 10, 11, 3, 3.5f},
    {"road transition: wheels roll onto a grate", Bank::Road, 1, 1, 12, 12.1f},
    {"road noise: the loop of the grate", Bank::Road, 7, 7, 12, 12.1f},
    {"turbo whistle: throttle opened", Bank::Turbo, 1, 1, 3, 4.5f},
    {"turbo blow-off: throttle closed", Bank::Turbo, 2, 4, 13, 13.3f},
    {"exhaust pop: throttle closed at high engine speed", Bank::Exhaust, 1, 5, 13.2f, 15},
    {"horn: a car comes towards the player", Bank::Street, 6, 7, 16.8f, 17.6f},
    {"rush: a car passes within 5 m", Bank::Street, 1, 3, 17.3f, 17.7f},
    {"wall: the car runs into it with its nose", Bank::Impact, 39, 41, 9.48f, 9.55f},
    {"wall: the car scrapes along it", Bank::Scrape, 1, 1, 9.48f, 9.7f},
    {"car: another one rubs along the side", Bank::Impact, 35, 38, 10.48f, 10.55f},
    {"landing: front wheels back on the ground after 0.3 s in the air", Bank::Impact, 42, 42, 7.88f, 7.95f},
    {"bottoming out: an impulse of the bump stops", Bank::Impact, 30, 32, 8.48f, 8.55f},
    {"lamp post: the car enters its sphere", Bank::Street, 1, 5, 11.2f, 11.45f},
    {"pillar: the car enters its sphere", Bank::Street, 9, 9, 11.2f, 11.45f},
    {"tunnel: the rush on the way in", Bank::Street, 12, 12, 13.48f, 13.55f},
    {"tunnel: the rush on the way out", Bank::Street, 13, 13, 15.48f, 15.55f},
    {"street prop: the player hits a garbage bag", Bank::Impact, 1, 3, 13.98f, 14.05f},
    {"street prop: the player hits a traffic cone", Bank::Impact, 4, 6, 14.23f, 14.3f},
    {"street prop: the player hits an oil drum", Bank::Impact, 7, 8, 14.48f, 14.55f},
    {"street prop: the player hits a saw horse", Bank::Impact, 9, 11, 14.73f, 14.8f},
    {"street prop: the player hits a shopping cart", Bank::Impact, 12, 13, 14.98f, 15.05f},
    {"street prop: the player hits a metal sign", Bank::Impact, 14, 16, 15.23f, 15.3f},
    {"street prop: the player hits a wooden sign", Bank::Impact, 17, 19, 15.48f, 15.55f},
    {"street prop: the player hits a trash can", Bank::Impact, 20, 22, 15.73f, 15.8f},
    {"street prop: the player hits a water drum", Bank::Impact, 23, 25, 15.98f, 16.05f},
    {"street prop: the water runs out of the drum at its first hit", Bank::Road, 4, 4, 15.98f, 16.05f},
    {"street prop: the player hits a wooden box", Bank::Impact, 26, 28, 16.23f, 16.3f},
    {"street prop: the player hits a metal fence", Bank::Impact, 29, 29, 16.48f, 16.55f},
};

// Largest change of the side the left wind comes from.
float wind_moves(const Mix& mix, float from, float to) {
    const auto first = mix.wind_pan.begin() + static_cast<std::ptrdiff_t>(from * 60);
    const auto range = std::minmax_element(first, mix.wind_pan.begin() + static_cast<std::ptrdiff_t>(to * 60));
    return *range.second - *range.first;
}

// The sounds that start no sample of their own.
void check_places(const Mix& mix) {
    check(wind_moves(mix, 10, 10.9f) < 0.001f && wind_moves(mix, 11.2f, 11.7f) > 0.05f,
          "Mix: wind: at a crossing it stays behind the car, " + str(wind_moves(mix, 11.2f, 11.7f)));
    const auto on = [&](float t) { return bool(mix.reflecting[static_cast<size_t>(t * 60)]); };
    check(!on(13.4f) && on(13.6f) && on(15.4f) && !on(15.6f), "Mix: tunnel: the walls reflect the exhaust inside");
}

void check_triggers(const Mix& mix) {
    for (const Expected& e : kExpected) {
        const bool heard = std::any_of(mix.played.begin(), mix.played.end(), [&](const Played& p) {
            return p.time >= e.from && p.time < e.to && p.sample.bank == e.bank && p.sample.slot >= e.first_slot &&
                   p.sample.slot <= e.last_slot;
        });
        check(heard, std::string("Mix: ") + e.name);
    }
    check(mix.city_group == 18, "Mix: city ambience: the player is in part A3");
    check(mix.missing == 0, "Mix: every sample is in its bank");
}

void check_levels(const std::vector<int16_t>& pcm) {
    const double idle = rms(pcm, 0.2, 0.9), start = rms(pcm, 3.2, 4), fast = rms(pcm, 7.6, 8);
    check(idle > 100 && start > idle * 1.3 && fast > idle * 1.3,
          "Mix: idle " + str(idle) + ", launch " + str(start) + ", fast " + str(fast));
    check(rms(pcm, 9.5, 9.8) > rms(pcm, 9.2, 9.5), "Mix: the hit on the wall raises the level");
}

}  // namespace

NFSU_TEST_DATA(audio_race_mix) {
    Mixer mixer(kRate);
    for (int g = 0; g < kSoundGroups; ++g)  // as in the game
        mixer.set_group_volume(static_cast<SoundGroup>(g), kDefaultGroupVolume);
    Mix mix = play_script(mixer, game_dir);
    check_triggers(mix);
    check_places(mix);
    check_levels(mix.pcm);
    const size_t played = mix.pcm.size() / 2;
    const std::string dir = path_join(exe_directory(), "../audio");
    make_directory(dir);
    write_wav(path_join(dir, "race_sounds.wav"), kRate, 2, mix.pcm.data(), played);

    // Loops end with the player, single sounds die away: silence after that.
    constexpr int kTail = 5 * kRate;
    mix.pcm.resize((played + kTail) * 2);
    mixer.render(mix.pcm.data() + played * 2, kTail);
    check(mixer.voice_count() == 0 && rms(mix.pcm, kSeconds + 4, kSeconds + 5) == 0, "Mix: silent after the end");
    check(mixer.clipped() < mix.pcm.size() / 2000, "Mix: " + str(double(mixer.clipped())) + " values clipped");
}
