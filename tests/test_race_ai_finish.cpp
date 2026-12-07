// Ganze Rennen mit der KI auf allen Rennstrecken (Karten 3514, 3522): Jeder Wagen (drei Gegner und das Spielerauto mit
// autodrive, ohne Verkehr) fährt eine Runde bzw. den ganzen Sprint und muss ins Ziel kommen. Vorher hingen auf 18 der
// 32 Strecken Autos in Schleifen von Rücksetzungen auf denselben Routenknoten (1006 vorwärts: alle vier 53- bis 68-mal
// auf Knoten 4), auf 1003 rückwärts brauchte der FOCUS 237 s und 10 Rücksetzungen (docs/module-race.md, Abschnitt
// "KI über ganze Rennen").
#include <float.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/career_race.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Grenzen der Rücksetzungen. Eine Schleife wie vorher setzt ein Auto alle 2 bis 8 s zurück, also Dutzende Male je
// Rennen; ein Unfall dann und wann bleibt erlaubt (die Routen-KI fährt nicht auf dem Straßennetz des Originals, siehe
// ai_driver.h). Gemessen am 07.12.2026 auf allen 32 Strecken (FPU 24 Bit): höchstens 3 je Auto, für alle vier zusammen
// höchstens 8 (1107, 8,2 km) bzw. 3 auf 3,1 km (1005), im Schnitt 1,7 je Rennen.
constexpr int kMaxResetsPerCar = 4;
constexpr float kResetsPerKm = 1.0f;  // alle Autos zusammen, dazu kResetsSpare
constexpr int kResetsSpare = 3;

// Wie im Spiel: Direct3D stellt die FPU beim Anlegen des Geräts auf 24 Bit (gfx/device.cpp). Die Rennen reagieren
// darauf (in 53 Bit andere Rücksetzungen); ohne das hinge das Ergebnis davon ab, ob vorher ein Testfall ein Gerät
// angelegt oder die FPU umgestellt hat (race_time_trials). Danach wieder wie vorher.
struct Fpu24 {
    unsigned int before = 0;
    Fpu24() {
        unsigned int now = 0;
        _controlfp_s(&before, 0, 0);
        _controlfp_s(&now, _PC_24, _MCW_PC);
    }
    ~Fpu24() {
        unsigned int now = 0;
        _controlfp_s(&now, before, _MCW_PC);
    }
    Fpu24(const Fpu24&) = delete;
    Fpu24& operator=(const Fpu24&) = delete;
};

struct Course {
    int id = 0;
    bool reverse = false;
    std::string name() const { return std::to_string(id) + (reverse ? "r" : ""); }
};

// Rundkurse 1001..1008 und Sprints 1102..1109, beide Richtungen (Schnellrennen erlaubt jede Richtung).
std::vector<Course> race_courses(const std::string& game_dir) {
    std::vector<Course> out;
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    for (const TrackInfo& info : load_track_infos(globalb)) {
        const bool race_track = (info.id >= 1001 && info.id <= 1008) || (info.id >= 1102 && info.id <= 1109);
        if (!race_track || !file_exists(path_join(game_dir, info.trackb_path()))) continue;
        for (int rev = 0; rev < 2; ++rev) out.push_back({info.id, rev != 0});
    }
    return out;
}

struct Outcome {
    std::vector<double> finish;  // Zielzeit, 0 = nicht im Ziel
    std::vector<int> resets;
    std::vector<std::string> where;  // Rücksetzungen mit Zeit, Ziel und Zonentyp
    int knocked = 0;
    float distance = 0;  // gefahrene Strecke je Auto (Runden mal Länge bzw. Sprint)
};

// Diagnose: NFSU_TEST_AI_TRACE=1 schreibt zu jeder Rücksetzung die Lage davor, NFSU_TEST_AI_WATCH="Teilnehmer,von,bis"
// (Rennzeit in s) den Verlauf eines Autos alle 0,25 s.
void watch(const RaceSimulation& sim) {
    const char* w = std::getenv("NFSU_TEST_AI_WATCH");
    if (!w || !*w) return;
    const char* a = std::strchr(w, ',');
    const char* b = a ? std::strchr(a + 1, ',') : nullptr;
    if (!b) return;
    const size_t who = size_t(std::atoi(w));
    const double t = sim.race().race_time();
    if (who >= sim.racer_count() || t < std::atof(a + 1) || t > std::atof(b + 1)) return;
    if (std::fmod(t, 0.25) >= RaceSimulation::kStep) return;
    const SimRacer& r = sim.racer(who);
    const VehicleState s = sim.state_of(who);
    const RouteSample& rs = sim.race().racer(who).sample;
    std::printf(
        "     t=%.2f (%.1f %.1f %.1f) %.0f km/h Gang %d Strecke %.0f quer %.1f Linie %.1f Gas %.2f Bremse %.2f "
        "Lenkung %+.2f Räder %d, Wand %d Auto %d%s\n",
        t, s.position.x, s.position.y, s.position.z, r.vehicle->speed() * 3.6f, r.vehicle->gear(), rs.distance,
        rs.lateral, r.ai ? r.ai->settings().lane_offset + r.ai->avoid_offset(rs.distance) : 0.0f,
        r.last_controls.throttle, r.last_controls.brake, r.last_controls.steer, r.vehicle->wheels_on_ground(),
        sim.wall_contacts(), sim.car_contacts(), r.ai && r.ai->recovering() ? " rückwärts" : "");
}

Outcome drive(const std::string& game_dir, const RaceSetup& setup, const std::string& name) {
    const bool trace = std::getenv("NFSU_TEST_AI_TRACE") != nullptr;
    RaceSimulation sim(game_dir, setup);
    Outcome o;
    const size_t n = sim.racer_count();
    o.finish.assign(n, 0);
    o.resets.assign(n, 0);
    o.where.assign(n, "");
    const Race& race = sim.race();
    o.distance = race.route().length() * float(race.lap_target());
    // Zeitgrenze: im Schnitt mindestens 8 m/s, dazu Countdown und Anlauf.
    const double limit = o.distance / 8.0 + 60.0;
    std::vector<VehicleState> before(n);
    double time = 0;
    while (time < limit && race.state() != RaceState::Finished) {
        for (size_t i = 0; i < n; ++i) before[i] = sim.state_of(i);
        sim.update(RaceSimulation::kStep);
        time += RaceSimulation::kStep;
        watch(sim);
        for (const RaceEvent& e : sim.take_events()) {
            if (e.racer < 0 || size_t(e.racer) >= n) continue;
            const size_t i = size_t(e.racer);
            if (e.type == RaceEventType::Finished) o.finish[i] = e.time;
            if (e.type == RaceEventType::KnockedOut) ++o.knocked;
            if (e.type != RaceEventType::Reset) continue;
            ++o.resets[i];
            char buf[96];
            std::snprintf(buf, sizeof(buf), " t=%.0f(%.0f %.0f %.0f Typ %d)", e.time, e.pose.position.x,
                          e.pose.position.y, e.pose.position.z, e.value);
            o.where[i] += buf;
            if (trace)
                std::printf("     %s %u Rücksetzung t=%.1f von (%.1f %.1f %.1f) %.0f km/h, Strecke %.0f, quer %.1f\n",
                            name.c_str(), unsigned(i), e.time, before[i].position.x, before[i].position.y,
                            before[i].position.z, std::sqrt(dot(before[i].velocity, before[i].velocity)) * 3.6f,
                            race.racer(i).sample.distance, race.racer(i).sample.lateral);
        }
    }
    return o;
}

// Prüft Ziel und Rücksetzungen, schreibt eine Zeile je Rennen. needed: so viele Autos müssen ins Ziel kommen.
void judge(const std::string& name, const Outcome& o, int needed) {
    std::string line = name + " (" + std::to_string(int(o.distance)) + " m):";
    int finished = 0, resets = 0, worst = 0;
    for (size_t i = 0; i < o.finish.size(); ++i) {
        char buf[48];
        std::snprintf(buf, sizeof(buf), " %.0f s/%d", o.finish[i], o.resets[i]);
        line += buf;
        finished += o.finish[i] > 0;
        resets += o.resets[i];
        worst = std::max(worst, o.resets[i]);
    }
    const int allowed = kResetsSpare + int(kResetsPerKm * o.distance / 1000.0f);
    check(finished >= needed && worst <= kMaxResetsPerCar && resets <= allowed,
          line + " (im Ziel " + std::to_string(finished) + " von " + std::to_string(needed) + ", Rücksetzungen " +
              std::to_string(resets) + " von höchstens " + std::to_string(allowed) + ")");
    for (size_t i = 0; i < o.finish.size(); ++i)
        if (o.resets[i] > 0) std::printf("     %s %u:%s\n", name.c_str(), unsigned(i), o.where[i].c_str());
}

}  // namespace

// Alle 32 Strecken mit Richtung, je eine Runde, ohne Verkehr. Rund 100 s. NFSU_TEST_AI_TRACK=1003r fährt nur eine.
NFSU_TEST_DATA(race_ai_finish_all_tracks) {
    const Fpu24 fpu;
    const char* only = std::getenv("NFSU_TEST_AI_TRACK");
    for (const Course& c : race_courses(game_dir)) {
        if (only && *only && c.name() != only) continue;
        RaceSetup setup;
        setup.track_id = c.id;
        setup.reverse = c.reverse;
        setup.laps = 1;
        setup.autodrive = true;
        setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
        // Diagnose: NFSU_TEST_AI_TRAFFIC=1..3 fährt mit Verkehr dieser Stufe (die Grenzen gelten für Rennen ohne).
        if (const char* level = std::getenv("NFSU_TEST_AI_TRAFFIC")) setup.traffic_level = std::atoi(level);
        if (const char* seed = std::getenv("NFSU_TEST_AI_SEED")) setup.seed = uint32_t(std::atoi(seed));
        if (const char* car = std::getenv("NFSU_TEST_AI_CAR")) setup.player_car = car;  // anderes Spielerauto
        const Outcome o = drive(game_dir, setup, c.name());
        judge(c.name(), o, int(o.finish.size()));
    }
}

// Lap Knock Out auf 1003 rückwärts über drei Runden wie in der Karriere (Events 5 und 10, Karte 3514): drei scheiden
// aus, einer gewinnt, keine Schleife von Rücksetzungen. Drei Runden fahren zweimal über die Naht der KI-Linie am Start.
NFSU_TEST_DATA(race_ai_knockout_1003r) {
    const Fpu24 fpu;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const std::vector<CareerEvent> events = load_career_events(frontb);
    const std::vector<CarPreset> presets = load_car_presets(frontb);
    for (const int id : {5, 10}) {
        const CareerEvent* e = find_career_event(events, id);
        check(e && e->mode == 5 && e->stages.size() == 1 && e->stages[0].track == 1003 && e->stages[0].reverse,
              "Event " + std::to_string(id) + ": Lap Knock Out auf 1003 rückwärts");
        if (!e) continue;
        const CareerRun run(*e, 1, career_entrants(*e, "MIATA", presets));
        RaceSetup setup = career_race_setup(run, {});
        setup.autodrive = true;
        const std::string name = "Event " + std::to_string(id);
        const Outcome o = drive(game_dir, setup, name);
        check(o.knocked == 3, name + ": drei ausgeschieden (" + std::to_string(o.knocked) + ")");
        judge(name, o, 1);
    }
}
