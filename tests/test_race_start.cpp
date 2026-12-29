// Start aller Rennstrecken (Karte 3508). Auf TRACKB1003 drehten sich nach LOS die KI-Autos quer, fuhren rückwärts
// und wurden nach 8 s zurückgesetzt: Route::smooth_at lag am Start 8 bis 12 m hinter at(), der Zielpunkt der KI lag
// damit hinter dem Auto. Auf 1008 rückwärts lief die KI-Linie aus einer Sackgasse der damaligen gierigen Suche neben
// der Straße, auf 1106 schoben sich Autos auf gemeinsamen Spuren (docs/race/rennablauf.md, Abschnitt "Start").
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "game/race_simulation.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr float kDeg = 57.29578f;

struct Start {
    TrackInfo info;
    bool reverse = false;
    std::string name() const { return std::to_string(info.id) + (reverse ? " rückwärts" : " vorwärts"); }
};

// Die 16 Rennstrecken (Rundkurse 1001..1008, Sprints 1102..1109) in beiden Richtungen.
std::vector<Start> race_starts(const std::string& game_dir) {
    std::vector<Start> out;
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    for (const TrackInfo& info : load_track_infos(globalb)) {
        const bool race_track = (info.id >= 1001 && info.id <= 1008) || (info.id >= 1102 && info.id <= 1109);
        if (!race_track || !file_exists(path_join(game_dir, info.trackb_path()))) continue;
        for (int rev = 0; rev < 2; ++rev) out.push_back({info, rev != 0});
    }
    return out;
}

RaceSetup start_setup(int track, bool reverse) {
    RaceSetup setup;
    setup.track_id = track;
    setup.reverse = reverse;
    setup.laps = 2;
    setup.autodrive = true;  // auch das Spielerauto fährt die KI
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    return setup;
}

float heading_of(Vec3 v) {
    return std::atan2(v.y, v.x);
}

}  // namespace

// Die geglättete Linie liegt in Fahrtrichtung dort, wo auch at() liegt: Auf die Route projiziert, trennen
// smooth_at(d) und at(d) nur wenige Meter. Vorher bis 16 m auf den Rundkursen (1003 am Start 8 m).
NFSU_TEST_DATA(route_smooth_follows_distance) {
    for (const Start& st : race_starts(game_dir)) {
        const TrackData track = load_track_data(ChunkFile::load(path_join(game_dir, st.info.trackb_path())));
        const Route route(track, st.reverse);
        float worst = 0, worst_at = 0, side = 0, side_at = 0;
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
        for (float d = 0; d < route.length(); d += 2.0f) {
            const RouteSample back = route.project(route.smooth_at(d).point);
            if (back.off_route > side) side = back.off_route, side_at = d;
            const float smooth = back.distance;
            const float line = route.project(route.at(d).point).distance;
            const float err = std::fabs(route.closed() ? route.wrap_distance(smooth, line) : smooth - line);
            if (err > worst) worst = err, worst_at = d;
        }
        check(worst < 3.0f, st.name() + ": smooth_at weicht in Fahrtrichtung höchstens " + std::to_string(worst) +
                                " m ab (bei " + std::to_string(int(worst_at)) + " m), seitlich " +
                                std::to_string(side) + " m (bei " + std::to_string(int(side_at)) + " m)");
    }
}

// Nach LOS fahren alle vier Autos (KI, Spieler mit autodrive) los: 5 s nach LOS mindestens 15 km/h schnell und 10 m
// auf der Route vorwärts, in den ersten 10 s weder Zurücksetzen noch mehr als 2 s Falschfahrt (ein Dreher nach einem
// Rempler wie auf 1107 rückwärts braucht 1,5 s). Gemessen am 07.12.2026: alle 32
// Starts mit mindestens 24 km/h und 17 m (1008 vorwärts, enge Kurve nach dem Start), sonst meist 60 bis 100 km/h und 45
// bis 75 m. Vorher lagen auf 1003 vorwärts drei Autos bei 2 bis 16 km/h und 2 bis 6 m.
NFSU_TEST_DATA(race_start_all_tracks) {
    constexpr float kMinSpeedKmh = 15.0f;
    constexpr float kMinForward = 10.0f;
    constexpr int kMaxWrongSteps = 2 * 60;
    const char* only = std::getenv("NFSU_TEST_START_TRACK");  // z. B. 1003 oder 1003r, sonst alle
    for (const Start& st : race_starts(game_dir)) {
        if (only && *only && (std::atoi(only) != st.info.id || (std::string(only).back() == 'r') != st.reverse))
            continue;
        RaceSimulation sim(game_dir, start_setup(st.info.id, st.reverse));
        const Race& race = sim.race();
        const size_t n = sim.racer_count();
        std::vector<float> start_d(n, 0), speed5(n, 0), forward5(n, 0);
        std::vector<int> resets(n, 0), wrong(n, 0);
        double go = -1, t = 0;
        while (t < 30 && (go < 0 || t < go + 10)) {
            sim.update(RaceSimulation::kStep);
            t += RaceSimulation::kStep;
            for (const RaceEvent& e : sim.take_events()) {
                if (e.type == RaceEventType::Go) {
                    go = t;
                    for (size_t i = 0; i < n; ++i) start_d[i] = race.racer(i).sample.distance;
                }
                if (go < 0 || e.racer < 0) continue;
                if (e.type == RaceEventType::Reset) ++resets[size_t(e.racer)];
            }
            for (size_t i = 0; go >= 0 && i < n; ++i) wrong[i] += race.racer(i).wrong_way;
            if (go >= 0 && speed5[0] == 0 && t >= go + 5) {
                for (size_t i = 0; i < n; ++i) {
                    const float d = race.racer(i).sample.distance;
                    speed5[i] = (std::max)(sim.racer(i).vehicle->speed() * 3.6f, 0.001f);
                    forward5[i] = race.route().closed() ? race.route().wrap_distance(d, start_d[i]) : d - start_d[i];
                }
            }
        }
        check(go >= 0, st.name() + ": LOS");
        std::string line = st.name() + ":";
        bool ok = true;
        for (size_t i = 0; i < n; ++i) {
            char buf[96];
            std::snprintf(buf, sizeof(buf), " %s %.0f km/h %.0f m%s%s", sim.racer(i).car.c_str(), speed5[i],
                          forward5[i], resets[i] ? " zurückgesetzt" : "", wrong[i] > kMaxWrongSteps ? " falsch" : "");
            line += buf;
            ok = ok && speed5[i] >= kMinSpeedKmh && forward5[i] >= kMinForward && !resets[i] &&
                 wrong[i] <= kMaxWrongSteps;
        }
        check(ok, line);
    }
}

// Diagnose: NFSU_TEST_START_TRACE=1003 oder 1003r schreibt Startaufstellung und den Verlauf der ersten 20 s je Auto
// (Lage, Tempo, Gang, Kurs gegen Routenrichtung, Eingaben, Zielpunkt der KI).
NFSU_TEST_DATA(race_start_trace) {
    const char* env = std::getenv("NFSU_TEST_START_TRACE");
    if (!env || !*env) return;
    const std::string arg = env;
    RaceSimulation sim(game_dir, start_setup(std::atoi(arg.c_str()), arg.back() == 'r'));
    const Race& race = sim.race();
    std::printf("     Grenzen:");
    for (float b : race.boundaries()) std::printf(" %.2f", b);
    std::printf(", Start %d, Ziel %d, Länge %.1f\n", race.start_index(), race.finish_index(), race.route().length());
    // Linie der KI (Spur plus Versatz aus follow_line) je 10 m um den Start, "?" = kein Boden unter dem Linienpunkt.
    const float d0 = race.route().project(sim.state_of(0).position).distance;
    for (size_t i = 0; i < sim.racer_count(); ++i)
        if (const AiDriver* ai = sim.racer(i).ai.get()) {
            std::printf("     Linie %u (Spur %+.1f) ab %.0f m:", unsigned(i), ai->settings().lane_offset, d0 - 100);
            for (int k = -10; k <= 20; ++k) {
                const float x = float(k) * 10.0f;
                const float shift = ai->avoid_offset(d0 + x);
                const Vec3 p = race.route().smooth_at(d0 + x, ai->settings().lane_offset + shift).point;
                float z = 0;
                std::printf(" %+.0f%s", shift, sim.collision().ground_height_at(p.x, p.y, z) ? "" : "?");
            }
            std::printf("\n");
        }
    double t = 0, next = 0;
    while (t < 20) {
        sim.update(RaceSimulation::kStep);
        t += RaceSimulation::kStep;
        for (const RaceEvent& e : sim.take_events())
            if (e.type != RaceEventType::Countdown && e.type != RaceEventType::Checkpoint)
                std::printf("     t=%.2f Ereignis %d Teilnehmer %d Wert %d\n", t, int(e.type), e.racer, e.value);
        if (t < next) continue;
        next += 0.5;
        for (size_t i = 0; i < sim.racer_count(); ++i) {
            const SimRacer& r = sim.racer(i);
            const VehicleState s = sim.state_of(i);
            const RacerStatus& st = race.racer(i);
            const Vec3 aim = r.ai ? r.ai->target_point() : Vec3{};
            std::printf(
                "     t=%5.2f %u (%.1f %.1f %.1f) %5.1f km/h Gang %d Kurs %6.1f Route %6.1f %7.1f m %5.2f %% "
                "quer %5.1f%s | Gas %.2f Bremse %.2f Hand %.0f Lenkung %+.2f | Ziel (%.1f %.1f)%s\n",
                t, unsigned(i), s.position.x, s.position.y, s.position.z, r.vehicle->speed() * 3.6f, r.vehicle->gear(),
                s.heading() * kDeg, heading_of(st.sample.tangent) * kDeg, st.sample.distance, st.percent,
                st.sample.lateral, st.wrong_way ? " falsch" : "", r.last_controls.throttle, r.last_controls.brake,
                r.last_controls.handbrake, r.last_controls.steer, aim.x, aim.y,
                r.ai && r.ai->recovering() ? " rückwärts" : "");
        }
        std::printf("     t=%5.2f Wandkontakte %d, Autokontakte %d\n", t, sim.wall_contacts(), sim.car_contacts());
    }
}
