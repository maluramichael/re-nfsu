// Integration: Rennen ohne Grafik mit Fahrphysik (vehicle), Kollision (collision), Rennablauf und KI (race).
// Alle Autos fahren per KI (Spieler mit autodrive) und müssen ins Ziel kommen.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"
#include "physics/car_info.h"
#include "physics/ground.h"
#include "physics/vehicle.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

struct SimResult {
    std::vector<double> finish;  // je Teilnehmer, 0 = nicht im Ziel
    std::vector<int> resets;
    int laps_counted = 0;
    double time = 0;
    int walls = 0;
};

SimResult run_race(const std::string& game_dir, int track, int laps, double limit) {
    RaceSetup setup;
    setup.track_id = track;
    setup.laps = laps;
    setup.autodrive = true;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    SimResult r;
    r.finish.assign(sim.racer_count(), 0);
    r.resets.assign(sim.racer_count(), 0);
    const float dt = RaceSimulation::kStep;
    double next_log = 30;
    while (r.time < limit && sim.race().state() != RaceState::Finished) {
        sim.update(dt);
        r.time += dt;
        for (const RaceEvent& e : sim.take_events()) {
            if (e.type == RaceEventType::Finished) r.finish[size_t(e.racer)] = e.time;
            if (e.type == RaceEventType::Reset && r.time > 0) ++r.resets[size_t(e.racer)];
            if (e.type == RaceEventType::LapCompleted) ++r.laps_counted;
        }
        if (r.time >= next_log) {
            next_log += 30;
            std::printf("     %d t=%3.0f s:", track, r.time);
            for (size_t i = 0; i < sim.racer_count(); ++i)
                std::printf(" %s %.1f%%/%.0fkmh", sim.racer(i).car.c_str(), sim.race().racer(i).percent,
                            sim.racer(i).vehicle->speed() * 3.6f);
            std::printf("\n");
        }
    }
    r.walls = sim.wall_contacts();
    return r;
}

void report(int track, const SimResult& r, size_t n) {
    for (size_t i = 0; i < n; ++i)
        std::printf("     %d Teilnehmer %u: Ziel %.1f s, %d Rücksetzungen\n", track, unsigned(i), r.finish[i], r.resets[i]);
    std::printf("     %d: %.0f s simuliert, %d Wandkontakte, %d Runden gezählt\n", track, r.time, r.walls, r.laps_counted);
}

}  // namespace

NFSU_TEST(race_sim_1001_circuit) {
    const SimResult r = run_race(game_dir, 1001, 1, 600);
    report(1001, r, r.finish.size());
    int finished = 0, resets = 0;
    for (size_t i = 0; i < r.finish.size(); ++i) finished += r.finish[i] > 0, resets += r.resets[i];
    check(finished == int(r.finish.size()), "1001: alle " + std::to_string(r.finish.size()) + " Autos im Ziel (" +
                                                std::to_string(finished) + ")");
    check(r.laps_counted >= int(r.finish.size()), "1001: Runden gezählt (" + std::to_string(r.laps_counted) + ")");
    check(r.walls > 0, "1001: Wände wirken (" + std::to_string(r.walls) + " Kontakte)");
    check(resets <= 8, "1001: höchstens 8 Rücksetzungen (" + std::to_string(resets) + ")");
}

NFSU_TEST(race_sim_1102_sprint) {
    const SimResult r = run_race(game_dir, 1102, 1, 600);
    report(1102, r, r.finish.size());
    int finished = 0;
    for (double f : r.finish) finished += f > 0;
    check(finished == int(r.finish.size()), "1102: alle Autos im Ziel (" + std::to_string(finished) + ")");
}

NFSU_TEST(vehicle_resolve_contact) {
    // Wandkontakt von außen: Auto fährt mit 10 m/s in +x gegen eine Wand mit Normale -x.
    FlatGround flat(0);
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    Vehicle v(find_car_info(infos, "RX7"), flat);
    v.reset({0, 0, 0}, 0);
    VehicleControls gas;
    gas.throttle = 1;
    for (int i = 0; i < 120; ++i) v.step(gas, 1.0f / 60.0f);
    const float x = v.position().x;
    const float vx = v.velocity().x;
    v.resolve_contact({-1, 0, 0}, 0.2f);
    check(std::fabs(v.position().x - (x - 0.2f)) < 1e-4f, "resolve_contact schiebt um die Tiefe heraus");
    check(vx > 5 && v.velocity().x < 0 && v.velocity().x > -0.3f * vx, "resolve_contact nimmt Fahrt in die Wand weg");
}
