// Karriere-Zeitfahrten (docs/race/zeitfahrten.md Abschnitt "Zeitfahrten"): Der Prüffahrer (game/racing_line.h)
// kommt ohne Zurücksetzen ins Ziel, und je Event steht neben seiner Zeit eine Rechnung, was die Fahrphysik hergäbe.
// Standard: nur Event 7. NFSU_TEST_TIME_TRIALS=all fährt alle sieben (rund 6 Minuten).
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "fpu24.h"
#include "game/career.h"
#include "game/career_race.h"
#include "physics/ground.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Beschleunigung je 1 m/s aus einer Vollgasfahrt auf ebener Fläche, mit Nitro ab dem ersten Bild.
std::vector<float> accel_table(const CarInfo& info, bool nitro) {
    const FlatGround flat(0);
    Vehicle car(info, flat);
    car.reset({0, 0, 0}, 0);
    VehicleControls gas;
    gas.throttle = 1;
    gas.nitrous = nitro;
    std::vector<float> accel(150, 0.0f), count(150, 0.0f);
    for (int i = 0; i < 60 * 90; ++i) {
        const float before = car.speed();
        car.step(gas, 1.0f / 60);
        const size_t bin = std::min<size_t>(149, size_t(before));
        accel[bin] += (car.speed() - before) * 60.0f;
        count[bin] += 1.0f;
    }
    float last = 8.0f;
    for (size_t k = 0; k < accel.size(); ++k)
        accel[k] = last = count[k] > 0 ? accel[k] / count[k] : (k < 10 ? last : 0.0f);
    return accel;
}

// Rechnung (Schätzung, keine Fahrt): die Linie mit 100 % der gemessenen Quer- und Bremsbeschleunigung, Gas aus einer
// Beschleunigungsfahrt auf ebener Fläche, mit Nitro aus einer zweiten Fahrt mit brennendem Nitro, solange der Vorrat
// reicht. Ohne Wände, Steigungen, Sprünge und Lenkfehler.
float estimate(RacingLine line, const CarInfo& info) {
    set_line_speeds(line, measure_line_settings(info, 1.0f));
    const std::vector<float> accel = accel_table(info, false);
    CarInfo burn = info;  // Tank, der die ganze Messfahrt reicht (ein Druck brennt den Rest nach einem Schuss)
    burn.nitrous_seconds = 400.0f;
    burn.nitrous_shots = 2;
    const std::vector<float> accel_nitro = info.nitrous_seconds > 0 ? accel_table(burn, true) : accel;

    float v = 0, t = 0, nitro = info.nitrous_seconds;
    for (size_t i = 1; i < line.points.size(); ++i) {
        const Vec3 d = line.points[i].pos - line.points[i - 1].pos;
        const float ds = std::sqrt(d.x * d.x + d.y * d.y);
        const size_t bin = std::min<size_t>(149, size_t(v));
        const float a = std::max(0.0f, nitro > 0 ? accel_nitro[bin] : accel[bin]);
        const float next = std::min(line.points[i].speed, std::sqrt(v * v + 2.0f * a * ds));
        const float dt = ds / std::max(1.0f, 0.5f * (v + next));
        if (next > v) nitro -= dt;
        v = next;
        t += dt;
    }
    return t;
}

}  // namespace

// The limit of all seven time trials reaches the race at every difficulty, other events have none.
NFSU_TEST_DATA(race_time_trial_limits) {
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    std::vector<uint32_t> ids;
    bool same = true, others_none = true;
    for (const CareerEvent& e : load_career_events(frontb)) {
        if (e.stages.empty()) continue;
        if (e.mode == 4) ids.push_back(e.id);
        for (int d = 0; d < 3; ++d) {
            const RaceSetup setup = career_race_setup(CareerRun(e, d, career_entrants(e, "MIATA", presets)), {});
            if (e.mode == 4)
                same = same && setup.time_trial && setup.time_limit > 0 && setup.time_limit == e.time_limit[d];
            else
                others_none = others_none && !setup.time_trial && setup.time_limit == 0;
            if (e.id == 7 && d == 0)
                check(RaceSimulation(game_dir, setup).time_limit() == 115.0, "event 7, easy: 115 s in the race");
        }
    }
    check(ids == std::vector<uint32_t>{7, 15, 26, 47, 68, 77, 97}, "the seven time trials");
    check(same, "limit of each difficulty in the race setup");
    check(others_none, "no limit in other events");
}

NFSU_TEST_DATA(race_time_trials) {
    const Fpu24 fpu;
    const char* wanted = std::getenv("NFSU_TEST_TIME_TRIALS");
    const bool all = wanted && std::string(wanted) == "all";
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const std::vector<CarTypeInfo> types = load_car_types(globalb);
    const std::vector<CarInfo> infos = load_car_infos(globalb);
    const std::vector<CarPreset> presets = load_car_presets(frontb);

    // Karriere in der Reihenfolge von Career::next_event: je Zeitfahrt die dann baubaren Teile, Autos und
    // Junkman-Belohnungen.
    Career career(load_career_events(frontb), load_upgrade_prices(frontb));
    career.new_game(types.at(kCareerStartCar).name, 1, types.at(kCareerStartCar).price);
    std::array<bool, 11> junkman{};
    int trials = 0;
    while (!career.finished()) {
        const uint32_t id = career.next_event();
        if (!id) break;
        const CareerEvent& e = *career.event(id);
        if (e.mode == 4) {
            ++trials;
            if (all || id == 7) {
                career.buy_unlocked_upgrades();
                const CareerRun run(e, 1, career_entrants(e, career.car(), presets));
                RaceSetup setup = career_race_setup(run, career.levels());
                setup.autodrive = true;
                RaceSimulation sim(game_dir, setup);
                const std::string name = "Event " + std::to_string(id);
                if (id == 7)  // Startmarker von 1102 rückwärts liegt 5,7 m unter der Straße (Race::ground_z)
                    check(sim.state_of(0).position.z > 62.0f, name + ": Start auf der Straße");
                const RacingLine line = sim.racer(0).pilot->line();

                UpgradeSpec spec;
                spec.level = career.levels();
                float best = 1e9f, best_junkman = 1e9f;
                std::string best_car, best_junkman_car;
                for (const CarTypeInfo& t : types) {
                    if (!all || t.is_traffic() || !career.car_unlocked(string_hash(t.name)) ||
                        !file_exists(path_join(path_join(path_join(game_dir, "Cars"), t.name), "GEOMETRY.BIN")))
                        continue;
                    const CarInfo& stock = find_car_info(infos, t.name);
                    const float plain = estimate(line, upgraded(stock, spec, DriveMode::Street));
                    UpgradeSpec with = spec;
                    with.junkman = junkman;
                    const float tuned = estimate(line, upgraded(stock, with, DriveMode::Street));
                    if (plain < best) best = plain, best_car = t.name;
                    if (tuned < best_junkman) best_junkman = tuned, best_junkman_car = t.name;
                }
                const float own = estimate(line, sim.racer(0).vehicle->info());

                int resets = 0;
                for (int i = 0; i < 60 * 400 && !sim.race().racer(0).finished; ++i) {
                    sim.update(RaceSimulation::kStep);
                    for (const RaceEvent& ev : sim.take_events()) resets += ev.type == RaceEventType::Reset;
                }
                const RacerStatus& me = sim.race().racer(0);
                check(me.finished && resets == 0, name + ": Prüffahrer im Ziel ohne Zurücksetzen");
                std::printf("     %s: Limit %.0f/%.0f/%.0f s, gefahren %.1f s (%s, Nitro %.0f s), gerechnet %.1f s",
                            name.c_str(), double(e.time_limit[0]), double(e.time_limit[1]), double(e.time_limit[2]),
                            me.finish_time, career.car().c_str(), double(sim.racer(0).vehicle->info().nitrous_seconds),
                            double(own));
                if (all)
                    std::printf(", bestes freies Auto %.1f s (%s), mit Junkman %.1f s (%s)", double(best),
                                best_car.c_str(), double(best_junkman), best_junkman_car.c_str());
                std::puts("");
            }
        }
        career.start_event(id);
        career.win_event(id, 1);
        for (const CareerReward& r :
             e.rewards)  // Junkman-Teile: Art 0, Stufe 4 (hier alle; im Spiel eines je Event, game/reward_parts.h)
            for (int path = 0; path < kUpgradePaths; ++path)
                if (r.kind == 0 && r.arg == 4 && int(r.value) == upgrade_category(path)) junkman[size_t(path)] = true;
    }
    check(trials == 7, "sieben Zeitfahrten in der Karriere (" + std::to_string(trials) + ")");
}
