// The computer's cars rev their engines before the start (engine/audio/start_revs.h).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "../app/race_sound_input.h"
#include "audio/engine_sound.h"
#include "audio/start_revs.h"
#include "check.h"
#include "game/race_simulation.h"
#include "scene/car_model.h"

using namespace nfsu;
using namespace nfsu::audio;
using nfsu::test::check;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kIdle = 900;
constexpr int kWaitFrames = 12 * 60;  // scene and countdown

EngineDrive idling() {
    EngineDrive d;
    d.rpm = kIdle;
    return d;
}

std::vector<EngineDrive> wait_for_go(uint32_t seed) {
    StartRevs revs(seed);
    std::vector<EngineDrive> heard;
    for (int i = 1; i <= kWaitFrames; ++i) heard.push_back(revs.update(idling(), float(kWaitFrames - i) * kDt, kDt));
    check(revs.over(), "over at GO");
    return heard;
}

}  // namespace

NFSU_TEST(audio_start_revs) {
    for (uint32_t seed = 0; seed < 200; ++seed) {
        const std::string name = "seed " + std::to_string(seed) + ": ";
        const std::vector<EngineDrive> heard = wait_for_go(seed);
        float highest = 0;
        size_t idle_frames = 0;
        for (const EngineDrive& d : heard) {
            check(d.rpm >= kIdle && d.rpm <= 10000, name + "between idle and maximum, " + std::to_string(d.rpm));
            check(d.load.value_or(0) >= 0 && d.load.value_or(0) <= 100, name + "load 0..100");
            highest = (std::max)(highest, d.rpm);
            idle_frames += d.rpm == kIdle;
        }
        check(highest > 9000, name + "goes to the top, " + std::to_string(highest));
        check(idle_frames > 30 && idle_frames < heard.size() / 2, name + "rests now and then");
        // From the last 0.4 s on the car sounds as it is.
        for (size_t i = heard.size() - 24; i < heard.size(); ++i)
            check(heard[i].rpm == kIdle && !heard[i].load, name + "back at idle before GO");
    }

    const std::vector<EngineDrive> one = wait_for_go(1), again = wait_for_go(1), other = wait_for_go(2);
    size_t apart = 0;
    for (size_t i = 0; i < one.size(); ++i) {
        check(one[i].rpm == again[i].rpm, "same seed, same revs");
        apart += std::fabs(one[i].rpm - other[i].rpm) > 500;
    }
    check(apart > one.size() / 2, "two cars differ, " + std::to_string(apart) + " frames");

    StartRevs revs(3);
    for (int i = 0; i < 120; ++i) revs.update(idling(), 5, kDt);
    EngineDrive driving = idling();
    driving.rpm = 7000;
    check(revs.update(driving, 0, kDt).rpm == 7000 && revs.over(), "after GO the car's own engine speed");
}

// Two opponents on the grid of a real race: their engines follow the revs, the player's idles.
NFSU_TEST_DATA(audio_start_revs_heard) {
    RaceSetup setup;
    setup.track_id = 1001;
    setup.opponent_cars = {"SKYLINE", "SUPRA"};
    const RaceSimulation sim(game_dir, setup);
    const CarCatalog catalog(game_dir);
    Mixer mixer(44100);
    EngineSounds engines(mixer, game_dir, app::engine_cars(sim, catalog.cars()));
    std::vector<StartRevs> revs = {StartRevs(1), StartRevs(2)};
    EngineFrame frame;
    std::vector<float> highest(3), last(3);
    float full_load = 0;
    size_t apart = 0;
    for (int i = 1; i <= kWaitFrames; ++i) {
        app::fill_engine_frame(frame, sim, {}, EngineView::Outside);
        for (size_t k = 0; k < revs.size(); ++k) {
            EngineDrive& drive = frame.cars[k + 1].drive;
            drive = revs[k].update(drive, float(kWaitFrames - i) * kDt, kDt);
        }
        engines.update(frame, kDt);
        for (size_t k = 0; k < last.size(); ++k) {
            last[k] = engines.car(k).tone().rpm;
            highest[k] = (std::max)(highest[k], last[k]);
        }
        full_load = (std::max)(full_load, engines.car(1).tone().load);
        apart += std::fabs(last[1] - last[2]) > 500;
    }
    const auto idle = [&](size_t k) { return frame.cars[k].drive.rpm; };
    check(highest[0] == idle(0), "the player's engine idles");
    for (size_t k = 1; k < last.size(); ++k)
        check(highest[k] > 9000 && last[k] == idle(k) && idle(k) < 3000,
              "opponent: up to " + std::to_string(highest[k]) + ", at GO " + std::to_string(last[k]));
    check(full_load > 80, "under load while it revs up, " + std::to_string(full_load));
    check(apart > size_t(kWaitFrames) / 3, "the two cars differ, " + std::to_string(apart) + " frames");
}
