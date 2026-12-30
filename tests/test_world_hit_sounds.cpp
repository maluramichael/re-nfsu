// The sound of hits on walls and cars (engine/audio/world_hit_sounds.h, app/hit_sound_input.h).
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

#include "../app/hit_sound_input.h"
#include "audio/game_sounds.h"
#include "audio/world_hit_sounds.h"
#include "check.h"
#include "game/race_simulation.h"
#include "road_drop.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

WorldHitSound wall_hit(HitPart part, float impulse = 30, Vec3 direction = {-1, 0, 0}) {
    WorldHitSound hit;
    hit.direction = direction;
    hit.impulse = impulse;
    hit.part = part;
    hit.by_player = true;
    return hit;
}

WorldHitSound road_hit(HitPart part, uint32_t polygon = 0, float x = 0) {
    WorldHitSound hit = wall_hit(part, 3, {0, 0, 1});
    hit.road_polygon = polygon;
    hit.position = {x, 0, 0};
    return hit;
}

WorldHitSound car_hit(HitPart part, float impulse = 30, int other = 1) {
    WorldHitSound hit = wall_hit(part, impulse, {});
    hit.other = other;
    return hit;
}

// The samples that start in this frame.
std::vector<SoundCommand> frame(WorldHitSounds& sounds, const std::vector<WorldHitSound>& hits) {
    RaceSoundInput in;
    in.world_hits = hits;
    std::vector<SoundCommand> out;
    sounds.update(in, kDt, out);
    out.erase(std::remove_if(out.begin(), out.end(), [](const SoundCommand& c) { return c.op != SoundOp::Once; }),
              out.end());
    return out;
}

void silence(WorldHitSounds& sounds, int frames) {
    for (int i = 0; i < frames; ++i) frame(sounds, {});
}

// The places a hit plays when it comes again and again.
std::vector<int> places(const std::shared_ptr<const SoundPatch>& rules, const WorldHitSound& hit, int times) {
    WorldHitSounds sounds(rules, 1);
    std::vector<int> out;
    for (int i = 0; i < times; ++i) {
        for (const SoundCommand& c : frame(sounds, {hit}))
            if (c.sample.bank == Bank::Impact) out.push_back(c.sample.slot);
        silence(sounds, 90);
    }
    return out;
}

float loudness(const std::shared_ptr<const SoundPatch>& rules, const WorldHitSound& hit) {
    WorldHitSounds sounds(rules, 1);
    const std::vector<SoundCommand> c = frame(sounds, {hit});
    return c.empty() ? 0.0f : c[0].volume;
}

void check_places(const std::shared_ptr<const SoundPatch>& rules) {
    using List = std::vector<int>;
    check(places(rules, wall_hit(HitPart::End), 4) == List{40, 41, 39, 40},
          "wall, nose or tail: places 39 to 41 in turn");
    check(places(rules, wall_hit(HitPart::Side), 5) == List{36, 37, 38, 35, 36}, "wall, side: places 35 to 38 in turn");
    check(places(rules, car_hit(HitPart::End), 4) == List{40, 41, 39, 40},
          "car, nose or tail: places 39 to 41 in turn");
    check(places(rules, car_hit(HitPart::Side), 5) == List{36, 37, 38, 35, 36}, "car, side: places 35 to 38 in turn");
}

}  // namespace

NFSU_TEST(audio_world_hit_contacts) {
    WorldHitSounds sounds(test::plain_impact(), 1);
    const WorldHitSound wall = wall_hit(HitPart::Side);
    check(frame(sounds, {wall}).size() == 1, "the first push sounds");
    size_t more = 0;
    for (int i = 0; i < 180; ++i) more += frame(sounds, {wall}).size();
    check(more == 0, "and only that one while the car stays at the wall");
    check(frame(sounds, {wall_hit(HitPart::End, 30, {0, 1, 0})}).size() == 1, "a wall across it is another one");
    check(frame(sounds, {car_hit(HitPart::Side)}).size() == 1, "so is a car");
    WorldHitSound swapped = car_hit(HitPart::Side);
    std::swap(swapped.car, swapped.other);
    check(frame(sounds, {swapped}).empty(), "the same two cars in the other order are one contact");
    size_t bend = 0;
    for (int i = 0; i <= 90; ++i) {
        const float angle = static_cast<float>(i) * 0.0175f;  // one degree a frame
        bend += frame(sounds, {wall_hit(HitPart::Side, 30, {-std::cos(angle), std::sin(angle), 0})}).size();
    }
    check(bend == 0, "along a bend it is still the same wall");
    silence(sounds, 21);
    check(frame(sounds, {wall}).size() == 1, "after 0.3 s apart it is a new contact");
    check(places(nullptr, wall, 1).empty(), "silent without the program of the bank");
}

// 0x531dd0
NFSU_TEST(audio_world_hit_road_parts) {
    const Vec3 forward{1, 0, 0}, from_below{0.3f, 0, 0.95f};
    check(app::part_on_track(forward, {0, 0, 1}, from_below) == HitPart::Floor, "upright on the road: the floor");
    check(app::part_on_track(forward, {0, 0, -1}, from_below) == HitPart::Roof, "upside down: the roof");
    check(app::part_on_track(forward, {0, 1, 0}, from_below) == HitPart::Roof, "on its side: sounds like the roof");
    check(app::part_on_track(forward, {0, 0.87f, 0.5f}, from_below) == HitPart::End, "tilted by 60 degrees: the nose");
    check(app::part_on_track(forward, {0, 0, -1}, {-1, 0, 0}) == HitPart::End, "a steep face in front: the nose");
    check(app::part_on_track(forward, {0, 0, 1}, {0, 1, 0}) == HitPart::Side, "a steep face beside it: the side");
}

NFSU_TEST(audio_world_hit_road) {
    using List = std::vector<int>;
    const auto rules = test::plain_impact();
    check(places(rules, road_hit(HitPart::Floor), 1) == List{31}, "floor: starts with sample 1");
    WorldHitSounds sounds(rules, 1);
    const auto next = [&](HitPart part, uint32_t polygon, float x) {
        const std::vector<SoundCommand> c = frame(sounds, {road_hit(part, polygon, x)});
        return c.empty() ? 0 : c[0].sample.slot;
    };
    check(next(HitPart::Roof, 1, 0) == 36, "roof: samples 5 to 8, as the side at a wall");
    check(next(HitPart::Roof, 1, 5) == 0, "the same polygon is the same contact, however far the car slides");
    check(next(HitPart::Roof, 2, 0.5f) == 0, "the next polygon within 1 m of the last sound: silent");
    check(next(HitPart::Roof, 2, 5) == 0, "and silent until that contact is over");
    check(next(HitPart::Roof, 3, 5) == 37, "a polygon further on sounds");
    check(next(HitPart::Floor, 4, 10) == 31 && next(HitPart::Floor, 5, 15) == 32 && next(HitPart::Floor, 6, 20) == 30,
          "floor: samples 0 to 2 in turn");
    check(frame(sounds, {wall_hit(HitPart::Side)}).at(0).sample.slot == 38, "a side counts on where the roof was");

    WorldHitSound rival = car_hit(HitPart::Side);
    rival.direction = wall_hit(HitPart::Side).direction;
    check(frame(sounds, {rival}).size() == 1, "a car beside it sounds, whatever the wall did");

    const float roof = loudness(rules, road_hit(HitPart::Roof)), floor = loudness(rules, road_hit(HitPart::Floor));
    check(std::fabs(roof - 22000 / 32767.0f) < 0.001f && std::fabs(floor - 20000 / 32767.0f) < 0.001f,
          "full at 3 t*m/s: 22000 for the roof, 20000 for the floor");
}

NFSU_TEST(audio_world_hit_volume) {
    const auto rules = test::plain_impact();
    check_places(rules);
    check(loudness(rules, wall_hit(HitPart::End, 51)) > 1.9f * loudness(rules, wall_hit(HitPart::End, 25)),
          "wall, nose: full at 51 t*m/s");
    check(loudness(rules, wall_hit(HitPart::Side, 39)) == loudness(rules, wall_hit(HitPart::Side, 80)),
          "wall, side: full at 39 t*m/s");
    check(loudness(rules, car_hit(HitPart::Side, 3)) == loudness(rules, car_hit(HitPart::Side, 30)),
          "car, side: full at 3 t*m/s");
    WorldHitSound far_away = wall_hit(HitPart::End);
    far_away.position = {90, 0, 0};
    check(loudness(rules, far_away) == 0, "90 m away: nothing to hear");
}

NFSU_TEST(audio_world_hit_voices) {
    WorldHitSounds sounds(test::plain_impact(), 1);
    std::vector<WorldHitSound> row;
    for (int i = 0; i < 6; ++i) {
        row.push_back(wall_hit(HitPart::End));
        row.back().car = i + 1;
        row.back().by_player = false;
        row.back().position = {10.0f + static_cast<float>(i), 0, 0};
    }
    check(frame(sounds, row).size() == 5, "five voices, the farthest of six cars stays silent");
    const std::vector<SoundCommand> c = frame(sounds, {wall_hit(HitPart::End)});
    check(c.size() == 1 && c[0].channel == LoopChannel::WorldHit5, "the player's hit takes the voice of the farthest");
}

// 0x531ac0
NFSU_TEST(audio_world_hit_sides) {
    const app::HeadedCar car{{0, 0, 0}, {1, 0, 0}};
    check(app::part_hit(car, {{0, 2, 0}, {1, 0, 0}}, {0.5f, 1, 0}) == HitPart::Side, "beside each other");
    check(app::part_hit(car, {{0, 2, 0}, {-1, 0, 0}}, {0.5f, 1, 0}) == HitPart::Side,
          "beside each other, in opposite directions");
    check(app::part_hit(car, {{4, 0, 0}, {1, 0, 0}}, {2, 0.2f, 0}) == HitPart::End, "nose to tail");
    check(app::part_hit(car, {{2, 2, 0}, {0, 1, 0}}, {2, 0, 0}) == HitPart::End, "one runs into the side of the other");
}

NFSU_TEST_DATA(audio_world_hit_bank) {
    const auto rules = load_race_sound_rules(race_sound_paths(game_dir, {})).world_impact;
    check(rules != nullptr, "the program for hits on the world");
    if (!rules) return;
    check_places(rules);
    struct Range {
        const char* name = "";
        WorldHitSound hit;
        std::array<float, 3> impulses{};  // t*m/s
    };
    for (const Range& r : {Range{"wall, nose", wall_hit(HitPart::End), {5, 15, 45}},
                           Range{"wall, side", wall_hit(HitPart::Side), {5, 15, 35}},
                           Range{"car, nose", car_hit(HitPart::End), {5, 15, 35}},
                           Range{"car, side", car_hit(HitPart::Side), {0.5f, 1, 2.5f}}}) {
        float last = 0;
        bool louder = true;
        for (const float impulse : r.impulses) {
            WorldHitSound hit = r.hit;
            hit.impulse = impulse;
            const float volume = loudness(rules, hit);
            louder = louder && volume > last;
            last = volume;
        }
        check(louder, std::string(r.name) + ": a harder hit is louder, up to " + std::to_string(last));
    }
}

// The bridge: full throttle out of the start of 1001, then a steer into the wall.
NFSU_TEST_DATA(audio_world_hit_from_race) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    RaceSimulation sim(game_dir, setup);
    std::vector<WorldHitSound> hits;
    float racing = 0;
    for (int step = 0; step < 60 * 30 && racing < 9.0f; ++step) {
        VehicleControls c;
        c.throttle = 1;
        c.steer = racing > 3.0f ? 0.4f : 0.0f;
        sim.set_player_controls(c);
        sim.update(kDt);
        if (sim.race().state() == RaceState::Running) racing += kDt;
        RaceSoundInput in;
        app::fill_world_hits(in, sim, sim.take_body_contacts());
        hits.insert(hits.end(), in.world_hits.begin(), in.world_hits.end());
    }
    check(!hits.empty(), "the car hits the wall " + std::to_string(hits.size()) + " times");
    if (hits.empty()) return;
    check(std::all_of(hits.begin(), hits.end(),
                      [](const WorldHitSound& h) { return h.other == WorldHitSound::kWall && h.by_player; }),
          "all of them are the player's, on a wall");
    check(hits.front().part == HitPart::End && hits.front().impulse > 10, "at first steeply, with its nose");
    check(hits.back().part == HitPart::Side, "then it slides along the wall with its side");
}

// The bridge: the player's car comes down on its roof with 20 m/s, or on its nose.
NFSU_TEST_DATA(audio_world_hit_road_from_race) {
    const std::vector<WorldHitSound> roof = test::road_drop(game_dir, {-1, 0.05f}).hits;
    check(!roof.empty(), "the roof on the road pushes " + std::to_string(roof.size()) + " times");
    check(std::all_of(roof.begin(), roof.end(),
                      [](const WorldHitSound& h) { return h.other == WorldHitSound::kWall && h.by_player; }),
          "all of them are the player's");
    if (!roof.empty())
        check(roof.front().road_polygon && roof.front().part == HitPart::Roof && roof.front().sliding > 10,
              "it lands on the roof and slides with " + std::to_string(roof.front().sliding) + " m/s");
    const std::vector<WorldHitSound> nose = test::road_drop(game_dir, {1, 0.4f}).hits;
    check(std::any_of(nose.begin(), nose.end(),
                      [](const WorldHitSound& h) { return h.road_polygon && h.part == HitPart::Floor; }),
          "nose down on its wheels: the floor touches the road");
}
