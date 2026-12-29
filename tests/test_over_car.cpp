// The driver of -autodrive has to use what an over-car (-overcar) can do. With the corner limits of a stock car it came
// last on 1001 since the opponents drive at the speeds of the original (NFS-7222).
#include <cstdio>
#include <string>

#include "check.h"
#include "fpu24.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr double kTimeLimit = 200.0;  // s with the countdown
// s, one lap from the start. The best lap the game files name for 1001 is 78.4 s, a stock car needs about 145 s here.
constexpr double kSlowestLap = 95.0;

}  // namespace

NFSU_TEST_DATA(over_car_wins_1001) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    setup.autodrive = true;
    setup.over_car = {2.0f, 2.0f};
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    double finish = 0;
    int resets = 0;
    for (double t = 0; t < kTimeLimit && finish == 0; t += RaceSimulation::kStep) {
        sim.update(RaceSimulation::kStep);
        for (const RaceEvent& e : sim.take_events()) {
            if (e.racer != 0) continue;
            if (e.type == RaceEventType::Finished) finish = e.time;
            if (e.type == RaceEventType::Reset) ++resets;
        }
    }
    const int place = sim.race().racer(0).position;
    char result[96];
    std::snprintf(result, sizeof(result), "over-car on 1001: place %d after %.2f s, %d resets", place, finish, resets);
    check(finish > 0 && finish < kSlowestLap && place == 1 && resets == 0, result);
}
