// The sound of scraping along a wall (engine/audio/scrape_sounds.h) and the program of its bank.
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

#include "../app/hit_sound_input.h"
#include "audio/scrape_sounds.h"
#include "audio/sound_bank.h"
#include "audio/sound_patch.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "road_drop.h"
#include "sound_module.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;

WorldHitSound wall(float sliding, Vec3 direction = {-1, 0, 0}) {
    WorldHitSound hit;
    hit.direction = direction;
    hit.impulse = 1;
    hit.sliding = sliding;
    hit.by_player = true;
    return hit;
}

WorldHitSound car(float sliding) {
    WorldHitSound hit = wall(sliding, {});
    hit.other = 1;
    return hit;
}

std::vector<SoundCommand> run(ScrapeSounds& sounds, const std::vector<WorldHitSound>& hits, int frames = 1) {
    RaceSoundInput in;
    in.world_hits = hits;
    std::vector<SoundCommand> out;
    for (int i = 0; i < frames; ++i) sounds.update(in, kDt, out);
    return out;
}

int count(const std::vector<SoundCommand>& c, SoundOp op) {
    return static_cast<int>(std::count_if(c.begin(), c.end(), [op](const SoundCommand& x) { return x.op == op; }));
}

// The last volume after a second along the wall.
float loudness(const std::shared_ptr<const SoundPatch>& rules, const WorldHitSound& hit) {
    ScrapeSounds sounds(rules, 1);
    const std::vector<SoundCommand> c = run(sounds, {hit}, 60);
    return c.empty() ? 0.0f : c.back().volume;
}

// Volume and pitch the program settles at.
PatchVoice settled(const std::shared_ptr<const SoundPatch>& patch, int sample, int strength) {
    PatchState s(patch);
    s.set(ImpactParam::Volume, kPatchFullVolume);
    s.set(ImpactParam::Pitch, kPatchPitchUnit);
    s.set(ImpactParam::Sample, sample);
    s.set(ImpactParam::Strength, strength);
    s.advance(1);
    return s.voices().at(0);
}

}  // namespace

NFSU_TEST(audio_scrape_contacts) {
    ScrapeSounds sounds(test::plain_scrape(), 1);
    std::vector<SoundCommand> c = run(sounds, {wall(20)}, 120);
    check(count(c, SoundOp::Start) == 1 && count(c, SoundOp::Stop) == 0, "wall: one loop as long as the car is at it");
    check(c.front().sample.bank == Bank::Scrape && c.front().sample.slot == 1, "wall: place 1 of its bank");
    c = run(sounds, {}, 17);
    check(count(c, SoundOp::Stop) == 0 && c.back().volume == c.front().volume, "it goes on for 0.3 s without a push");
    c = run(sounds, {}, 5);
    check(!c.empty() && c.back().volume < 0.8f * c.front().volume, "then it fades");
    check(count(run(sounds, {}, 6), SoundOp::Stop) == 1, "and ends 0.43 s after the last push");
    check(run(sounds, {}, 60).empty(), "silent away from the wall");
    check(run(sounds, {car(20)}, 60).empty(), "two cars that rub against each other do not scrape, as in the original");

    c = run(sounds, {wall(20), wall(20, {0, 1, 0})}, 2);
    check(count(c, SoundOp::Start) == 2, "a corner: each wall has its own sound");
    c.clear();
    sounds.mute(c);
    check(c.size() == 2 && c[0].volume == 0 && c[1].volume == 0, "silent in a pause");
    ScrapeSounds none(nullptr, 1);
    check(run(none, {wall(20)}, 10).empty(), "silent without the program of the bank");
}

// Each polygon of the road is a contact of its own, with the sound of a wall.
NFSU_TEST(audio_scrape_road) {
    const auto rules = test::plain_scrape();
    WorldHitSound first = wall(20, {0, 0, 1});
    first.road_polygon = 1;
    WorldHitSound second = first;
    second.road_polygon = 2;
    ScrapeSounds sounds(rules, 1);
    std::vector<SoundCommand> c = run(sounds, {first}, 60);
    check(count(c, SoundOp::Start) == 1 && c.front().sample.slot == 1, "on the road: one loop, place 1");
    check(c.back().volume == loudness(rules, wall(20)), "as loud as along a wall at the same speed");
    c = run(sounds, {second}, 30);
    check(count(c, SoundOp::Start) == 1 && count(c, SoundOp::Stop) == 1, "the next polygon takes over from the last");
}

NFSU_TEST(audio_scrape_strength) {
    const auto rules = test::plain_scrape();
    const float half = loudness(rules, wall(20)), full = loudness(rules, wall(40));
    check(half > 0.45f * full && half < 0.55f * full, "20 m/s along the wall is half of the full strength");
    check(loudness(rules, wall(70)) == full, "full from 40 m/s on");
    check(std::fabs(full - 20000 / 32767.0f) < 0.001f, "at most 20000 of 32767");
    WorldHitSound far_away = wall(40);
    far_away.position = {90, 0, 0};
    check(loudness(rules, far_away) == 0, "90 m away: nothing to hear");
}

// The bank has one sample only, whatever index the program gets.
NFSU_TEST_DATA(audio_scrape_samples) {
    const std::string path = path_join(game_dir, "Sound/IG_GLOBAL/SCRAPE_MB.abk");
    const auto patch = SoundPatch::load(path, "SCRAPE_WORLD");
    check(patch->voice_count() == 1, "scraping: one voice");
    check(SoundBank::load(path).samples().size() == 1, "scraping: one sample in the bank");
    bool first = true;
    for (int sample = 0; sample <= 16; ++sample) first = first && settled(patch, sample, 100).slot == 1;
    check(first, "scraping: every index plays place 1");
    const PatchVoice slow = settled(patch, 0, 20), medium = settled(patch, 0, 70), fast = settled(patch, 0, 127);
    check(slow.volume > 0 && medium.volume > 3 * slow.volume && fast.volume > 3 * medium.volume,
          "scraping: louder with the strength, " + std::to_string(slow.volume) + ", " + std::to_string(medium.volume) +
              ", " + std::to_string(fast.volume));
    check(slow.pitch < medium.pitch && medium.pitch < fast.pitch,
          "scraping: higher with the strength, " + std::to_string(slow.pitch) + ", " + std::to_string(medium.pitch) +
              ", " + std::to_string(fast.pitch));
    check(loudness(patch, wall(35)) > 0.05f, "scraping: heard at 35 m/s");
}

// The bridge: full throttle out of the start of 1001, then a gentle steer into the wall and away from it.
NFSU_TEST_DATA(audio_scrape_from_race) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    RaceSimulation sim(game_dir, setup);
    ScrapeSounds sounds(SoundPatch::load(path_join(game_dir, "Sound/IG_GLOBAL/SCRAPE_MB.abk"), "SCRAPE_WORLD"), 1);
    std::vector<SoundCommand> all;
    float racing = 0, fastest = 0;
    for (int step = 0; step < 60 * 30 && racing < 9.0f; ++step) {
        VehicleControls c;
        c.throttle = 1;
        c.steer = racing > 3.0f ? 0.2f : 0.0f;
        sim.set_player_controls(c);
        sim.update(kDt);
        if (sim.race().state() == RaceState::Running) racing += kDt;
        RaceSoundInput in;
        in.ear = sim.racer(0).vehicle->position();
        app::fill_world_hits(in, sim, sim.take_body_contacts());
        for (const WorldHitSound& hit : in.world_hits) fastest = (std::max)(fastest, hit.sliding);
        sounds.update(in, kDt, all);
    }
    check(fastest > 15, "the car scrapes along the wall with " + std::to_string(fastest) + " m/s");
    const int starts = count(all, SoundOp::Start);
    check(starts >= 1 && starts < 10, "and is heard, started " + std::to_string(starts) + " times");
}

NFSU_TEST_DATA(audio_scrape_road_from_race) {
    ScrapeSounds sounds(SoundPatch::load(path_join(game_dir, "Sound/IG_GLOBAL/SCRAPE_MB.abk"), "SCRAPE_WORLD"), 1);
    const std::vector<SoundCommand> all = test::road_drop(game_dir, {-1, 0.05f}, &sounds).scrape;
    float loudest = 0;
    for (const SoundCommand& c : all) loudest = (std::max)(loudest, c.volume);
    const int starts = count(all, SoundOp::Start);
    check(starts >= 1 && loudest > 0.01f, "a car that slides on its roof scrapes, started " + std::to_string(starts) +
                                              " times, volume " + std::to_string(loudest));
}
