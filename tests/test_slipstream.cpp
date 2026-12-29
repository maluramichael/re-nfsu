// Slipstream (physics/slipstream.h) against 0x426450 of Speed.exe 1.4, run in a CPU emulator (docs/module-dynamics.md).
#include <cmath>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/slipstream.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST(slipstream_original) {
    struct Case {
        std::vector<SlipstreamSource> ahead;  // seen from a car at the origin
        float want;
    };
    const std::vector<Case> cases = {
        // Distance and speed, straight ahead.
        {{{{4, 0, 0}, {0.5f, 0, 0}}}, 0},
        {{{{4, 0, 0}, {3, 0, 0}}}, 0.3f},
        {{{{8, 0, 0}, {5, 0, 0}}}, 0.3f},
        {{{{8, 0, 0}, {20, 0, 0}}}, 0.6227273f},
        {{{{4, 0, 0}, {44, 0, 0}}}, 0.9f},
        {{{{8, 0, 0}, {44, 0, 0}}}, 0.7941177f},
        {{{{15, 0, 0}, {44, 0, 0}}}, 0.5003677f},
        {{{{30, 0, 0}, {44, 0, 0}}}, 0},
        {{{{45, 0, 0}, {150, 0, 0}}}, 0.3625f},
        {{{{45, 0, 0}, {200, 0, 0}}}, 0.3625f},
        {{{{60.5f, 0, 0}, {200, 0, 0}}}, 0},
        // Beside the axis: the car in front turned by 3, 12 and 19 degrees, then 8 and 17 degrees off to the side.
        {{{{8, 0, 0}, {43.9397f, 2.30278f, 0}}}, 0.7869064f},
        {{{{8, 0, 0}, {43.0385f, 9.14811f, 0}}}, 0.5424396f},
        {{{{8, 0, 0}, {41.6028f, 14.325f, 0}}}, 0},
        {{{{9.90268f, 1.39173f, 0}, {44, 0, 0}}}, 0.6204604f},
        {{{{9.56305f, 2.92372f, 0}, {44, 0, 0}}}, 0},
        {{{{8, 0, 2}, {44, 0, 0}}}, 0.1905459f},
        // Behind, and more than one car.
        {{{{-8, 0, 0}, {44, 0, 0}}}, 0},
        {{{{15, 0, 0}, {44, 0, 0}}, {{22, 1, 0}, {43.9732f, 1.53558f, 0}}}, 0.5900033f},
        {{{{8, 0, 0}, {44, 0, 0}}, {{15, 0, 0}, {44, 0, 0}}}, 0.9f},
    };
    for (size_t i = 0; i < cases.size(); ++i) {
        std::vector<SlipstreamSource> all = {{{0, 0, 0}, {44, 0, 0}}};
        all.insert(all.end(), cases[i].ahead.begin(), cases[i].ahead.end());
        const float got = slipstream(0, all);
        check(std::fabs(got - cases[i].want) < 2e-5f,
              "case " + std::to_string(i) + ": " + std::to_string(got) + ", want " + std::to_string(cases[i].want));
    }
}

// Two equal cars at full throttle, 10 m apart. The one behind gains only through the slipstream.
NFSU_TEST_DATA(slipstream_follower_is_faster) {
    const Fpu24 fpu;
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const CarInfo& info = find_car_info(infos, "RX7");
    const FlatGround ground;
    const auto gain = [&](bool wake) {
        Vehicle lead(info, ground), chaser(info, ground);
        lead.reset({10, 0, 0}, 0);
        chaser.reset({0, 0, 0}, 0);
        lead.glide(lead.position(), 0, 40, true);
        chaser.glide(chaser.position(), 0, 40, true);
        VehicleControls c;
        c.throttle = 1;
        for (int i = 0; i < 180; ++i) {
            if (wake)
                chaser.set_slipstream(slipstream(
                    0, {{chaser.center_of_mass(), chaser.velocity()}, {lead.center_of_mass(), lead.velocity()}}));
            lead.step(c, 1.0f / 60);
            chaser.step(c, 1.0f / 60);
        }
        return chaser.speed() - lead.speed();
    };
    const float with = gain(true), without = gain(false);
    check(with > 0.8f && std::fabs(without) < 0.01f,
          "faster after 3 s: " + std::to_string(with) + " m/s, without slipstream " + std::to_string(without));
}

// The race sets the factor for the player and the opponents, from the state before the step.
NFSU_TEST_DATA(slipstream_in_the_race) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1106;  // three cars spend more than 130 steps each in a slipstream
    setup.laps = 1;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    setup.traffic_level = 0;
    RaceSimulation sim(game_dir, setup);
    std::vector<int> steps(sim.racer_count(), 0);
    int wrong = 0;
    for (int step = 0; step < 60 * 60; ++step) {
        std::vector<SlipstreamSource> before;
        before.reserve(sim.racer_count());
        for (size_t i = 0; i < sim.racer_count(); ++i)
            before.push_back({sim.racer(i).vehicle->center_of_mass(), sim.racer(i).vehicle->velocity()});
        sim.update(RaceSimulation::kStep);
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            const float got = sim.racer(i).vehicle->slipstream();
            wrong += got != slipstream(i, before);
            steps[i] += got > 0;
        }
    }
    std::string text;
    int cars = 0;
    for (const int n : steps) text += " " + std::to_string(n), cars += n > 0;
    check(wrong == 0 && cars >= 2, "steps in a slipstream per car:" + text + ", wrong: " + std::to_string(wrong));
}
