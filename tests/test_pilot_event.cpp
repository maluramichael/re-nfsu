// Messfahrt des Autopilot-Fahrers für einzelne Karriere-Events ohne Grafik und Menüs (docs/durchspielen.md
// "Messfahrten"). Nur ein Messwerkzeug: Die Events davor gelten als gewonnen, das belegt nichts über den Weg dorthin.
// Ohne NFSU_PILOT_EVENT tut der Fall nichts.
//   NFSU_PILOT_EVENT=7,15   Events
//   NFSU_PILOT_ATTEMPTS=4   höchstens so viele Fahrweisen je Etappe (Vorgabe 1)
//   NFSU_PILOT_CAR=1.8,2.2  Über-Auto Leistung,Griff (Vorgabe kAutopilotCar)
//   NFSU_PILOT_TRACE=1      alle 5 s Ort, Tempo und Fortschritt
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/career.h"
#include "game/career_race.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

int env_int(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return v ? std::atoi(v) : fallback;
}

}  // namespace

NFSU_TEST_DATA(pilot_event) {
    const char* wanted = std::getenv("NFSU_PILOT_EVENT");
    if (!wanted) return;
    const Fpu24 fpu;
    OverCar over = test::kPilotCar;
    if (const char* car = std::getenv("NFSU_PILOT_CAR")) std::sscanf(car, "%f,%f", &over.power, &over.grip);
    const int attempts = env_int("NFSU_PILOT_ATTEMPTS", 1);
    const bool trace = env_int("NFSU_PILOT_TRACE", 0) != 0;

    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarTypeInfo> types = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const std::vector<CarPreset> presets = load_car_presets(frontb);

    for (const char* p = wanted; p && *p;) {
        const uint32_t target = uint32_t(std::atoi(p));
        while (*p && *p != ',') ++p;
        if (*p) ++p;

        Career career(load_career_events(frontb), load_upgrade_prices(frontb));
        career.new_game(types.at(kCareerStartCar).name, 1, types.at(kCareerStartCar).price);
        uint32_t id = 0;
        while ((id = career.next_event()) != 0 && id != target) {
            career.start_event(id);
            career.win_event(id, 1);
        }
        if (id != target) {
            check(false, "Event " + std::to_string(target) + " nicht erreichbar");
            continue;
        }
        career.buy_unlocked_upgrades();
        const CareerEvent& e = *career.event(target);
        CareerRun run(e, 1, career_entrants(e, career.car(), presets));
        for (;;) {
            bool won = false;
            for (int attempt = 0; attempt < attempts && !won; ++attempt) {
                const auto start = std::chrono::steady_clock::now();
                RaceSetup setup = career_race_setup(run, career.levels());
                setup.over_car = over;
                RaceSimulation sim(game_dir, setup);
                float next_trace = 0;
                const test::PilotDrive d = test::drive_with_pilot(
                    sim, setup.mode == DriveMode::Drag, 420, attempt, [&](const RaceSimulation& s) {
                        if (!trace || float(s.race().race_time()) < next_trace) return;
                        next_trace += 5;
                        const Vehicle& v = *s.racer(0).vehicle;
                        std::printf("       t %5.1f  (%6.0f, %6.0f, %5.1f) %3.0f km/h Fortschritt %.3f\n",
                                    s.race().race_time(), v.position().x, v.position().y, v.position().z,
                                    v.speed() * 3.6f, s.race().racer(0).progress);
                    });
                run.record_stage(career_stage_rows(sim, run));
                won = career_stage_won(run, run.rows(run.stage_index()));
                const RacerStatus& me = sim.race().racer(0);
                const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                std::printf("     Event %u Etappe %d Strecke %d%s Versuch %d: %s, Platz %d, %.1f s%s", target,
                            run.stage_index() + 1, setup.track_id, setup.reverse ? " rückwärts" : "", attempt + 1,
                            won ? "vorn" : "nicht vorn", run.row(run.stage_index(), 0)->place, me.finish_time,
                            me.finished ? "" : " (nicht im Ziel)");
                if (e.mode == 4) std::printf(", Limit %.0f s", double(e.time_limit[1]));
                if (sim.drift() && !sim.drift()->leaderboard().empty())
                    std::printf(", %.0f Punkte (Sieger %.0f)", sim.drift()->total(),
                                double(sim.drift()->leaderboard().front().points));
                std::printf(", Fortschritt %.2f, %d mal zurückgesetzt, %.0f s echt\n", me.progress, d.respots, wall);
                std::fflush(stdout);
            }
            if (!run.advance()) break;
        }
    }
}
