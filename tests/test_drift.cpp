// Drift-Wertung (game/drift_scoring) gegen die Spezifikation in docs/drift/.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "assets/car_presets.h"
#include "assets/chunk.h"
#include "assets/collision.h"
#include "assets/track_data.h"
#include "career_before.h"
#include "check.h"
#include "core/file.h"
#include "fpu24.h"
#include "game/career_race.h"
#include "game/drift_scoring.h"
#include "game/race_simulation.h"
#include "game/rubber_band.h"
#include "pilot_drive.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

DriftFrame drifting(double now, float progress, float slip) {
    DriftFrame f;
    f.dt = 1.0f / 60.0f;
    f.now = now;
    f.speed = f.forward_speed = 20.0f;
    f.slip = slip;
    f.yaw_rate = slip > 0 ? 0.5f : 0.0f;  // gleiches Vorzeichen: kein Gegendrehen
    f.progress = progress;
    f.x = f.y = 1e6f;  // außerhalb aller Zonen
    return f;
}

}  // namespace

NFSU_TEST_DATA(drift_scoring) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const StyleItemDesc d = load_style_item(globalb, 0);
    check(d.continuous && std::fabs(d.min_time - 0.1f) < 1e-6f && std::fabs(d.abort_time - 0.3f) < 1e-6f &&
              d.limit == 50.0f && d.cap == 0.0f && d.rate == 120.0f,
          "Driftposten aus 0x34a07: fortlaufend, 0.1 s, 0.3 s, Grenze 50, Rate 120");
    const RacerAiTuning t = load_racer_ai_tuning(globalb);
    check(std::fabs(t.v[224 + 17] - 0.025f) < 1e-6f && std::fabs(t.v[224 + 21 * 9 + 18] - 1.1f) < 1e-6f &&
              std::fabs(t.v[482] - 0.3f) < 1e-6f && std::fabs(t.v[482 + 20 + 7] - 0.75f) < 1e-6f,
          "Skill-Spanne lo/hi und Verteilung aus RacerAITuning (0.025, 1.1, 0.3, 0.75)");

    // Gleichmäßige Drift, Klasse 0: I = (20 / 10.0833)^2 * 0.4 = 1.574, Rohsumme 188.8 je s, gültig nach 0.27 s,
    // x2 ab 350 Punkten der laufenden Drift.
    DriftScoring s(d, t, 0, 400, 1, {}, 0, {"A", "B", "C"}, 1);
    double now = 1;
    float progress = 0;
    int frames_to_x2 = 0;
    for (int i = 0; i < 180; ++i) {
        now += 1.0 / 60.0;
        progress += 0.0005f;
        s.update(drifting(now, progress, 0.4f));
        if (s.multiplier() == 2 && !frames_to_x2) frames_to_x2 = i + 1;
    }
    const float running = s.current();
    check(s.valid() && running > 700 && running < 850 && frames_to_x2 > 100 && frames_to_x2 < 130,
          "3 s Drift: gültig, " + std::to_string(running) + " Punkte, x2 nach " + std::to_string(frames_to_x2) +
              " Bildern");
    for (int i = 0; i < 30; ++i) {
        now += 1.0 / 60.0;
        progress += 0.0005f;
        s.update(drifting(now, progress, 0.0f));
    }
    check(std::fabs(s.total() - running) < 30 && s.current() == 0,
          "Ende nach 0.3 s: gutgeschrieben " + std::to_string(s.total()));
    // Neue Drift, dann Stoß: verfällt, Multiplikator 1, Summe bleibt.
    const float before = s.total();
    for (int i = 0; i < 60; ++i) {
        now += 1.0 / 60.0;
        progress += 0.0005f;
        s.update(drifting(now, progress, 0.4f));
    }
    DriftFrame hit = drifting(now + 1.0 / 60.0, progress + 0.0005f, 0.4f);
    hit.impact = 10;
    s.update(hit);
    check(s.dropped() && s.multiplier() == 1 && s.total() == before, "Stoß: Drift verfällt, x1, Summe bleibt");

    // Gegner punkten in den Zonen Typ 6 von 1301, einmal je Runde.
    const TrackData td = load_track_data(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1301.lzc")));
    const TrackZone* zone = nullptr;
    int zones6 = 0;
    for (const TrackZone& z : td.zones)
        if (z.type == DriftScoring::kDriftZone) {
            ++zones6;
            if (!zone && z.selector <= 0 && z.tail[6] > 0) zone = &z;
        }
    check(zones6 >= 3 && zone, "TRACKB1301: " + std::to_string(zones6) + " Zonen Typ 6");
    if (!zone) return;
    DriftScoring z(d, t, 0, 400, 1, td.zones, 0, {"A", "B", "C"}, 7);
    DriftFrame in = drifting(2, 0.1f, 0);
    in.x = in.y = 0;
    for (const Vec3& p : zone->polygon)
        in.x += p.x / float(zone->polygon.size()), in.y += p.y / float(zone->polygon.size());
    check(zone->contains(in.x, in.y), "Mitte der Zone liegt in der Zone");
    in.lap = 0;
    z.update(in);
    const float first = z.leaderboard()[0].points;
    z.update(in);
    check(first > 0 && z.leaderboard()[0].points == first && z.player_place() == 4,
          "Zone in Runde 0: Gegner führen mit " + std::to_string(first) + ", kein zweites Mal je Runde");
}

NFSU_TEST_DATA(drift_finish_keeps_the_board) {
    const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
    const StyleItemDesc d = load_style_item(globalb, 0);
    const RacerAiTuning t = load_racer_ai_tuning(globalb);
    // One zone around the start gives the opponents their points.
    TrackZone zone;
    zone.type = DriftScoring::kDriftZone;
    zone.selector = -1;
    zone.polygon = {{-10, -10, 0}, {10, -10, 0}, {10, 10, 0}, {-10, 10, 0}};
    zone.tail[6] = 5000;
    DriftFrame in = drifting(2, 0.1f, 0);
    in.x = in.y = 0;
    DriftScoring z(d, t, 0, 400, 1, {zone}, 0, {"A", "B", "C"}, 7);
    z.update(in);
    const float first = z.leaderboard()[0].points;
    check(first > 0 && z.player_place() == 4, "the opponents lead with " + std::to_string(first));

    // The finish leaves the opponents their points and counts a drift that is still valid for the player's place.
    DriftFrame end = drifting(3, 0.2f, 0);
    end.finished = true;
    for (int i = 0; i < 10; ++i) z.update(end);
    check(z.leaderboard()[0].points == first && !z.leaderboard()[0].human && z.player_place() == 4,
          "Finish: the leader keeps " + std::to_string(z.leaderboard()[0].points) + " points");
    DriftScoring w(d, t, 0, 400, 1, {zone}, 0, {"A", "B", "C"}, 7);
    w.update(in);
    float along = in.progress;
    double at = in.now;
    while (w.current() <= first + 100 && at < in.now + 60) {
        at += 1.0 / 60.0;
        along += 0.0001f;
        w.update(drifting(at, along, 0.4f));
    }
    check(w.valid() && w.player_place() == 4, "a running drift is not on the board yet");
    end.now = at + 1.0 / 60.0;
    w.update(end);
    check(w.player_place() == 1 && w.leaderboard()[0].human && w.leaderboard()[0].points == w.total() &&
              w.leaderboard()[1].points == first,
          "Finish: the valid drift wins with " + std::to_string(w.total()) + " to " + std::to_string(first));
}

NFSU_TEST_DATA(drift_race_sim) {
    RaceSetup setup;
    setup.track_id = 1301;
    setup.laps = 1;
    setup.autodrive = true;
    setup.mode = DriveMode::Drift;
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    float best = 0;
    for (int i = 0; i < 60 * 90 && !sim.race().racer(0).finished; ++i) {
        sim.update(1.0f / 60.0f);
        best = std::max(best, sim.drift()->current());
    }
    const DriftScoring* d = sim.drift();
    std::printf("     1301 Drift: Ziel %d, Punkte %.0f, beste laufende %.0f, Platz %d, Gegner %.0f / %.0f / %.0f\n",
                int(sim.race().racer(0).finished), d->total(), best, d->player_place(), d->leaderboard()[0].points,
                d->leaderboard()[1].points, d->leaderboard()[2].points);
    check(sim.racer_count() == 1 && d->leaderboard().size() == 4, "Drift: allein auf der Strecke, 4 Wertungssätze");
    check(d->leaderboard()[0].points > 0, "Drift: Wertungsgegner haben Punkte aus den Zonen");
}

// Der Autopilot (Über-Auto) sammelt mit Eingaben wie ein Spieler mehr Punkte als die Wertungsgegner.
NFSU_TEST_DATA(drift_autopilot) {
    const Fpu24 fpu;
    RaceSetup setup;
    setup.track_id = 1301;
    setup.laps = 2;
    setup.mode = DriveMode::Drift;
    setup.over_car = autopilot_car(setup.mode);
    setup.opponent_cars = {"FOCUS", "CIVIC", "ECLIPSE"};
    RaceSimulation sim(game_dir, setup);
    nfsu::test::drive_with_pilot(sim, 300);
    const DriftScoring* d = sim.drift();
    check(sim.race().racer(0).finished, "Autopilot fährt beide Runden zu Ende");
    // Er driftet, gewinnt aber noch nicht jede Wertung (docs/durchspielen.md).
    check(d->total() > 4000, "Autopilot sammelt Driftpunkte: " + std::to_string(int(d->total())) + ", Platz " +
                                 std::to_string(d->player_place()));
}

// Event 18 with the GOLF as it comes, without the over-car. The best rival has 24221 points, the search 55571 and the
// driver before it 31301 (NFS-6482).
NFSU_TEST_DATA(drift_pilot_stock_car) {
    constexpr float kLead = 1.6f;
    const Fpu24 fpu;
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    const Career career = nfsu::test::career_before(game_dir, "GOLF", 18);
    const CareerEvent& event = *career.event(18);
    const CareerRun run(event, 1, career_entrants(event, career.car(), load_car_presets(frontb)));
    RaceSetup setup = career_race_setup(run, career.levels());
    setup.seed = uint32_t(setup.track_id);
    RaceSimulation sim(game_dir, setup);
    nfsu::test::drive_with_pilot(sim, 300);
    float rival = 0;  // points of the best opponent
    for (const DriftScore& s : sim.drift()->leaderboard())
        if (!s.human) rival = std::max(rival, s.points);
    check(sim.race().racer(0).finished && rival > 0 && sim.drift()->total() > kLead * rival,
          "event 18 won on the first attempt, " + std::to_string(int(sim.drift()->total())) + " points against " +
              std::to_string(int(rival)));
}

NFSU_TEST_DATA(drift_bonus_surface) {
    // Belag je Bodenpolygon der Driftstrecken; Belag 3 gibt den Bonus (0x43e6e0,
    // docs/drift/ablauf-und-multiplikator.md 3.3).
    int with3 = 0;
    for (int id = 1301; id <= 1308; ++id) {
        const CollisionData c =
            CollisionData::load(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(id) + ".lzc")));
        int count[256] = {};
        for (const CollisionPolygon& p : c.polygons())
            if (p.is_ground()) ++count[p.surface];
        std::printf("     %d Belag:", id);
        for (int s = 0; s < 256; ++s)
            if (count[s]) std::printf(" %d:%d", s, count[s]);
        std::printf("\n");
        with3 += count[3] > 0;
    }
    check(with3 > 0, "Belag 3 kommt auf " + std::to_string(with3) + " von 8 Driftstrecken vor");
}
