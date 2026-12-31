// Messfahrt des Autopilot-Fahrers für einzelne Karriere-Events ohne Grafik und Menüs (docs/durchspielen.md
// "Messfahrten"). Nur ein Messwerkzeug: Die Events davor gelten als gewonnen, das belegt nichts über den Weg dorthin.
// Ohne NFSU_PILOT_EVENT tut der Fall nichts.
//   NFSU_PILOT_EVENT=7,15   internal event ids: 1..84 and 86..113 (there is no 85), 113 is the finale
//   NFSU_PILOT_ATTEMPTS=4   höchstens so viele Fahrweisen je Etappe (Vorgabe 1)
//   NFSU_PILOT_CAR=3,2.2    over-car power,grip (default none, as the autopilot drives)
//   NFSU_PILOT_MODEL=MIATA  the player's car (default GOLF, the one the autopilot buys in a run from the start)
//   NFSU_PILOT_SEED=5       added to the seed of the race (default 0 = as in the game): is a win robust or luck?
//   NFSU_PILOT_FIRST=2      first way of driving (default 0), to measure a single one
//   NFSU_PILOT_DIFFICULTY=2 0 easy, 1 medium (default), 2 hard: time trial limit and opponents follow it
//   NFSU_PILOT_CLASSES_LOWER=1  parts taken off until the car is one performance class lower
//   NFSU_PILOT_TRACE=0.5    alle 0,5 s Ort, Tempo und Fortschritt (Drag: auch Spur, freie Strecke, Hitze)
// Je Stelle über 45 Grad Rollwinkel eine Zeile "Rolle" mit Rennzeit, Dauer, Winkel, Tempo und Ort.
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "autopilot/car_setup.h"
#include "career_before.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/career.h"
#include "game/career_race.h"
#include "physics/roll_watch.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Simulated seconds after which a run is given up. The game has no limit: the stock car needs 440 s for the 6 laps of
// event 96.
constexpr double kRaceLimit = 1200;

void print_roll(const RollSpot& s) {
    std::printf("       Rolle t %5.1f, %.1f s, %3.0f Grad, %3.0f km/h, (%6.0f, %6.0f, %5.1f)\n", s.start,
                s.end - s.start, s.peak, s.speed * 3.6f, s.pos.x, s.pos.y, s.pos.z);
}

int env_int(const char* name, int fallback) {
    const char* v = std::getenv(name);
    return v ? std::atoi(v) : fallback;
}

// The parts of the career car, so many performance classes lower than with all of them.
std::array<int, 11> classes_lower(const std::string& game_dir, const Career& career, int classes) {
    const std::vector<CarInfo> infos = load_car_infos(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    UpgradeSpec spec;
    spec.level = career.levels();
    for (int i = 0; i < classes; ++i)
        if (const auto lower = autopilot::one_class_lower(find_car_info(infos, career.car()), spec)) spec = *lower;
    return spec.level;
}

}  // namespace

NFSU_TEST_DATA(pilot_event) {
    const char* wanted = std::getenv("NFSU_PILOT_EVENT");
    if (!wanted) return;
    const Fpu24 fpu;
    OverCar over;
    const char* car = std::getenv("NFSU_PILOT_CAR");
    if (car) std::sscanf(car, "%f,%f", &over.power, &over.grip);
    const int attempts = env_int("NFSU_PILOT_ATTEMPTS", 1);
    const int first = env_int("NFSU_PILOT_FIRST", 0);
    const int seed = env_int("NFSU_PILOT_SEED", 0);
    const int difficulty = env_int("NFSU_PILOT_DIFFICULTY", 1);
    const char* every = std::getenv("NFSU_PILOT_TRACE");
    const float trace = every ? float(std::atof(every)) : 0.0f;

    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CarTypeInfo> types = load_car_types(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    const char* model = std::getenv("NFSU_PILOT_MODEL");
    const std::string player = model ? model : "GOLF";
    const auto type = std::find_if(types.begin(), types.end(), [&](const CarTypeInfo& t) { return t.name == player; });
    if (type == types.end()) {
        check(false, "no car " + player);
        return;
    }

    for (const char* p = wanted; p && *p;) {
        const uint32_t target = uint32_t(std::atoi(p));
        while (*p && *p != ',') ++p;
        if (*p) ++p;

        Career career = test::career_before(frontb, *type, target);
        if (career.next_event() != target) {
            check(false,
                  "Event " + std::to_string(target) + (career.event(target) ? " not reachable" : " does not exist"));
            continue;
        }
        const CareerEvent& e = *career.event(target);
        CareerRun run(e, difficulty, career_entrants(e, career.car(), presets));
        const std::array<int, 11> levels = classes_lower(game_dir, career, env_int("NFSU_PILOT_CLASSES_LOWER", 0));
        for (;;) {
            bool won = false;
            for (int attempt = first; attempt < first + attempts && !won; ++attempt) {
                const auto start = std::chrono::steady_clock::now();
                RaceSetup setup = career_race_setup(run, levels);
                setup.over_car = over;
                setup.seed = uint32_t(setup.track_id + seed);  // wie app/race_mode mit festem Zeitschritt
                RaceSimulation sim(game_dir, setup);
                float next_trace = 0;
                RollWatch roll;
                const test::PilotDrive d =
                    test::drive_with_pilot(sim, kRaceLimit, attempt, [&](const RaceSimulation& s) {
                        if (roll.update(*s.racer(0).vehicle, float(s.race().race_time()))) print_roll(roll.spot());
                        if (trace <= 0 || float(s.race().race_time()) < next_trace) return;
                        next_trace += trace;
                        const Vehicle& v = *s.racer(0).vehicle;
                        std::printf(
                            "       t %5.1f  (%6.0f, %6.0f, %5.1f) %3.0f km/h Fortschritt %.3f Rolle %3.0f Wand %d\n",
                            s.race().race_time(), v.position().x, v.position().y, v.position().z, v.speed() * 3.6f,
                            s.race().racer(0).progress, roll_degrees(v), s.wall_contacts());
                        if (const DragRace* drag = s.drag()) {
                            const DragWay way = drag->best_way(0);
                            std::printf("         Spur %5.1f, beste %5.1f frei %4.0f, Gang %d Hitze %.2f Status %d\n",
                                        drag->car(0).lane, way.lane, way.free, v.gear(), v.engine_heat(),
                                        drag->car(0).status);
                        }
                    });
                if (roll.finish()) print_roll(roll.spot());
                run.record_stage(career_stage_rows(sim, run));
                won = career_stage_won(run, run.rows(run.stage_index()));
                const RacerStatus& me = sim.race().racer(0);
                const double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
                std::printf("     Event %u Etappe %d Strecke %d%s Versuch %d: %s, Platz %d, %.1f s%s", target,
                            run.stage_index() + 1, setup.track_id, setup.reverse ? " rückwärts" : "", attempt + 1,
                            won ? "vorn" : "nicht vorn", run.row(run.stage_index(), 0)->place, me.finish_time,
                            me.finished ? "" : " (nicht im Ziel)");
                if (e.mode == 4) std::printf(", Limit %.0f s", double(e.time_limit[run.difficulty()]));
                if (const DriftScoring* drift = sim.drift()) {
                    float rival = 0;  // points of the best opponent
                    for (const DriftScore& s : drift->leaderboard())
                        if (!s.human) rival = (std::max)(rival, s.points);
                    std::printf(", %.0f Punkte (best rival %.0f)", drift->total(), rival);
                }
                if (const DragRace* drag = sim.drag()) {
                    double rival = 0;  // s, the fastest opponent at the finish so far, 0: none yet
                    for (size_t k = 1; k < sim.racer_count(); ++k)
                        if (const RacerStatus& r = sim.race().racer(k);
                            r.finished && (rival == 0 || r.finish_time < rival))
                            rival = r.finish_time;
                    std::printf(", rival %.2f s, status %d", rival, drag->car(0).status);
                }
                double fastest = 0;  // s, the first opponent at the finish, 0: none yet
                float follower = 0;  // progress of the best opponent
                for (size_t k = 1; k < sim.racer_count(); ++k) {
                    const RacerStatus& r = sim.race().racer(k);
                    if (r.finished && (fastest == 0 || r.finish_time < fastest)) fastest = r.finish_time;
                    follower = (std::max)(follower, r.progress);
                }
                if (fastest > 0)
                    std::printf(", %+.1f s to the first", me.finish_time - fastest);
                else if (sim.racer_count() > 1)
                    std::printf(", %.0f m ahead", (me.progress - follower) * sim.race().route().length());
                std::printf(", Wand %d, Verkehr %d, Autos %d", sim.wall_contacts(), sim.traffic_contacts(),
                            sim.car_contacts());
                std::printf(", Fortschritt %.2f, %d mal zurückgesetzt, %.0f s echt\n", me.progress, d.respots, wall);
                std::fflush(stdout);
            }
            if (!run.advance()) break;
        }
    }
}
