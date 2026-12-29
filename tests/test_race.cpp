// Paket "race": Streckendaten (TRACKB, GLOBALB, FrontB), Route, Rennablauf und KI gegen echte Spieldateien
// und Werte aus Caliko06 (docs/re/track.md, race_setup.md, assets.md).
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "game/ai_driver.h"
#include "game/race.h"
#include "game/route.h"
#include "physics/ground.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

const float kPi = 3.14159265358979f;

std::string fmt(const char* f, double a, double b = 0, double c = 0) {
    char buf[256];
    std::snprintf(buf, sizeof(buf), f, a, b, c);
    return buf;
}

float angle_diff(float a, float b) {
    float d = std::fmod(std::fabs(a - b), 2 * kPi);
    return d > kPi ? 2 * kPi - d : d;
}

TrackData load_1001(const std::string& game) {
    return load_track_data(ChunkFile::load(path_join(game, "Tracks/TRACKB1001.lzc")));
}

std::vector<TrackInfo> load_infos(const std::string& game) {
    return load_track_infos(ChunkFile::load(path_join(game, "Global/GLOBALB.BUN")));
}

// Gerade offene Strecke entlang +x, 1000 m, Knoten alle 100 m, ohne Marker: für Sprint und Rückfallwerte.
TrackData straight_track() {
    TrackData d;
    RoutePath p;
    p.closed = false;
    p.first_node = 0;
    p.end_node = 11;
    p.spline_points = 11;
    p.length = 1000.0f;
    d.paths.push_back(p);
    for (int i = 0; i <= 10; ++i) {
        RouteNode n;
        n.x = 100.0f * float(i);
        n.distance = 100.0f * float(i);
        d.nodes.push_back(n);
    }
    return d;
}

// Auto auf der Straßenmitte. Die Route ist eben (z = 0); ohne Kollision fehlt die echte Höhe, deshalb
// z = 100 m: über jeder z-Grenze der Rücksetzzonen (Typ 3 in 1001: 40 m, die Straße liegt dort bei 63 m).
// smooth_at statt at: Die Polylinie schneidet Kurven und streift dann Ecken der Rücksetzzonen (Typ 2),
// die an Seitenstraßen bis auf 2 m an die Sehne reichen.
VehicleState state_at(const Route& route, float distance, float speed, float z = 100.0f) {
    const RouteSample s = route.smooth_at(distance);
    VehicleState v;
    v.position = {s.point.x, s.point.y, z};
    v.forward = s.tangent;
    v.velocity = s.tangent * speed;
    return v;
}

int count(const std::vector<RaceEvent>& ev, RaceEventType t) {
    int n = 0;
    for (const RaceEvent& e : ev) n += e.type == t;
    return n;
}

// Countdown durchlaufen lassen, Autos stehen dabei.
void run_countdown(Race& race, const std::vector<VehicleState>& standing, std::vector<RaceEvent>& log) {
    race.start();
    for (int i = 0; i < 200 && race.state() == RaceState::Countdown; ++i) {
        race.update(1.0f / 30.0f, standing);
        for (const RaceEvent& e : race.take_events()) log.push_back(e);
    }
}

}  // namespace

NFSU_TEST_DATA(race_track_infos) {
    const std::vector<TrackInfo> infos = load_infos(game_dir);
    // Caliko06 assets.md: 0x34201 hat 31 Zeilen.
    check(infos.size() == 31, "GLOBALB: " + std::to_string(infos.size()) + " Strecken (erwartet 31)");
    const TrackInfo* t = find_track(infos, 1001);
    check(t && t->name == "CT1 - Market St." && t->region == "L1RA",
          "GLOBALB: 1001 = \"" + (t ? t->name : std::string("?")) + "\", Region " + (t ? t->region : std::string("?")));
    // race_setup.md: +0x69 offen; track.md: 1001..1008 geschlossen, 1102..1109 offen.
    int wrong = 0;
    for (const TrackInfo& i : infos) {
        if (i.id >= 1001 && i.id <= 1008 && i.open) ++wrong;
        if (i.id >= 1102 && i.id <= 1109 && !i.open) ++wrong;
    }
    check(wrong == 0, "GLOBALB: offen-Flag +0x69 passt zu Rundkurs/Sprint (" + std::to_string(wrong) + " falsch)");
}

NFSU_TEST_DATA(race_all_tracks_load) {
    const std::vector<TrackInfo> infos = load_infos(game_dir);
    int loaded = 0, missing = 0;
    for (const TrackInfo& info : infos) {
        const std::string path = path_join(game_dir, info.trackb_path());
        if (!file_exists(path)) {
            ++missing;
            std::printf("     Hinweis: %s fehlt, übersprungen\n", info.trackb_path().c_str());
            continue;
        }
        const std::string tag = "TRACKB" + std::to_string(info.id) + ": ";
        const TrackData d = load_track_data(ChunkFile::load(path));
        ++loaded;
        // assets.md: jede Strecke hat genau eine Route (0x34148 Größe 40).
        check(d.paths.size() == 1, tag + std::to_string(d.paths.size()) + " Routen (erwartet 1)");
        const RoutePath& p = d.paths[0];
        const bool race_track = (info.id >= 1001 && info.id <= 1008) || (info.id >= 1102 && info.id <= 1109);
        if (race_track) {
            check(p.closed == !info.open, tag + "geschlossen = " + std::to_string(p.closed) +
                                              ", TrackInfo offen = " + std::to_string(info.open));
            // track.md: 22..100 Knoten, Länge 2,9..8,2 km.
            const int nodes = p.end_node - p.first_node;
            check(nodes >= 20 && nodes <= 100 && p.length > 2800 && p.length < 8300,
                  tag + std::to_string(nodes) + fmt(" Knoten, %.1f m", p.length));
        }
        int bad_order = 0;
        for (int i = p.first_node + 1; i < p.end_node; ++i)
            if (!(d.nodes[i].distance > d.nodes[i - 1].distance)) ++bad_order;
        check(bad_order == 0, tag + "Knotenstrecke +0x10 steigt (" + std::to_string(bad_order) + " Ausreißer)");
        int bad_zone = 0;
        for (const TrackZone& z : d.zones)
            if (z.type < 0 || z.type > 10 || z.polygon.size() < 3) ++bad_zone;
        check(bad_zone == 0, tag + std::to_string(d.zones.size()) + " Zonen, Typ 0..10 mit Polygon (" +
                                 std::to_string(bad_zone) + " falsch)");
        const Route fwd(d, false), back(d, true);
        const RouteSample s0 = fwd.project(fwd.node_position(0));
        check(s0.off_route < 0.01f && fwd.length() == p.length, tag + "Route baut, Knoten 0 liegt auf ihr");
        if (race_track) {
            const Race race(d, RaceConfig{2, false, info.open});
            const std::vector<StartPose> grid = race.grid(4);
            check(grid.size() == 4, tag + "Startaufstellung für 4 Autos");
        }
    }
    check(loaded >= 1, "Strecken: " + std::to_string(loaded) + " geladen, " + std::to_string(missing) + " fehlen noch");
    check(file_exists(path_join(game_dir, "Tracks/TRACKB1001.lzc")), "TRACKB1001.lzc vorhanden");
}

NFSU_TEST_DATA(race_markers_1001) {
    const TrackData d = load_1001(game_dir);
    // Alle Markernamen von 1001 sind Namen, die Speed.exe sucht (Zeichenketten 0x6ca4e8..0x6cae20).
    const char* known[] = {"ForwardStartingPosition", "BackwardStartingPosition", "ForwardStartLine",
                           "BackwardStartLine",       "ForwardFinishLine",        "BackwardFinishLine",
                           "SplitTimeBoundary1",      "SplitTimeBoundary2",       "SplitTimeBoundary3"};
    int unknown = 0;
    for (const TrackMarker& m : d.markers) {
        bool ok = false;
        for (const char* k : known) ok = ok || m.name_hash == string_hash(k);
        if (!ok) ++unknown;
    }
    check(d.markers.size() == 20 && unknown == 0, "TRACKB1001: " + std::to_string(d.markers.size()) + " Marker, " +
                                                      std::to_string(unknown) + " mit unbekanntem Namen");
    check(d.marker_count("ForwardStartingPosition") == 8 && d.marker_count("BackwardStartingPosition") == 8,
          "TRACKB1001: je 8 Startplätze vorwärts und rückwärts");

    // Winkelkonvention: Startplatz-Richtung = Routenrichtung am Start (atan2, 65536 je Umdrehung).
    for (int rev = 0; rev < 2; ++rev) {
        const Race race(d, RaceConfig{2, rev != 0, false});
        const std::vector<StartPose> grid = race.grid(8);
        float worst = 0;
        for (const StartPose& g : grid) {
            const RouteSample s = race.route().project(g.position);
            worst = std::fmax(worst, angle_diff(g.heading, std::atan2(s.tangent.y, s.tangent.x)));
        }
        check(grid.size() == 8 && worst < 20.0f * kPi / 180.0f,
              std::string(rev ? "rückwärts" : "vorwärts") +
                  fmt(": Startplätze zeigen entlang der Route (max %.1f Grad)", worst * 180 / kPi));
        // Startplätze stehen hinter der Startlinie (Rundkurs: die Startlinie ist auch das Ziel).
        float behind = -100;
        for (const StartPose& g : grid) {
            const float pct = race.route().project(g.position).fraction * 100.0f;
            float d_pct = pct - race.boundaries()[race.start_index()];
            if (d_pct > 50) d_pct -= 100;
            behind = std::fmax(behind, d_pct);
        }
        check(behind < 0,
              std::string(rev ? "rückwärts" : "vorwärts") + fmt(": Startplätze vor der Linie (%.2f %%)", behind));
    }

    const Race race(d, RaceConfig{2, false, false});
    const std::vector<float>& b = race.boundaries();
    // Start, Split 1, Split 2 aus Markern; kein Split 3; Rundkurs: Ziel = Start (0x434810).
    check(b.size() == 3 && race.finish_index() == race.start_index(),
          "1001: " + std::to_string(b.size()) + " Grenzen, Ziel = Start");
    if (b.size() == 3)
        check(b[0] < 2 && b[1] > 25 && b[1] < 45 && b[2] > 55 && b[2] < 75,
              fmt("1001: Start %.2f %%, Split 1 %.2f %%, Split 2 %.2f %%", b[0], b[1], b[2]));
}

NFSU_TEST_DATA(race_route_wrap_1001) {
    const TrackData d = load_1001(game_dir);
    const Route r(d, false);
    // Länge aus +0xc (4410,57 m), nicht die Summe der Teilstücke (rund 4398 m).
    check(std::fabs(r.length() - 4410.57f) < 0.01f, fmt("1001: Routenlänge %.2f m", r.length()));
    const Vec3 n0 = r.node_position(0);
    const Vec3 t = r.node_tangent(0);
    const RouteSample before = r.project(n0 - t * 2.0f);
    const RouteSample after = r.project(n0 + t * 2.0f);
    const float step = r.wrap_distance(after.distance, before.distance);
    check(before.distance > r.length() - 5 && after.distance < 5 && step > 3 && step < 5,
          fmt("1001: über Knoten 0 stetig (vorher %.2f, nachher %.2f, Schritt %.2f)", before.distance, after.distance,
              step));
    // Knotenstrecke +0x10 wird übernommen.
    check(std::fabs(r.project(r.node_position(50)).distance - d.nodes[50].distance) < 0.01f,
          "1001: Knoten 50 liegt bei seiner Strecke +0x10");
    const Route rev(d, true);
    // Mitte des Teilstücks 50 -> 51, damit die Richtung eindeutig ist.
    const Vec3 mid = (r.node_position(50) + r.node_position(51)) * 0.5f;
    const RouteSample fs = r.project(mid);
    const RouteSample rs = rev.project(mid);
    check(std::fabs(rs.distance - (r.length() - fs.distance)) < 0.01f && dot(rs.tangent, fs.tangent) < -0.999f,
          fmt("1001 rückwärts: Strecke %.2f = Länge - %.2f, Richtung umgekehrt", rs.distance, fs.distance));
}

NFSU_TEST_DATA(race_laps_closed_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{2, false, false});
    race.add_racer("Spieler", true);
    const std::vector<StartPose> grid = race.grid(1);
    const Route& route = race.route();
    float dist = route.project(grid[0].position).distance;
    std::vector<RaceEvent> log;
    run_countdown(race, {state_at(route, dist, 0)}, log);
    check(count(log, RaceEventType::Countdown) == 3 && count(log, RaceEventType::Go) == 1 &&
              race.state() == RaceState::Running,
          "Countdown 3, 2, 1, GO");

    // Fahrt mit 40 m/s entlang der Route, bis das Rennen endet.
    const float speed = 40.0f, dt = 1.0f / 30.0f;
    int crossings = 0;
    float prev_pct = race.racer(0).percent;
    const float start_pct = race.boundaries()[race.start_index()];
    for (int i = 0; i < 20000 && race.state() == RaceState::Running; ++i) {
        dist += speed * dt;
        race.update(dt, {state_at(route, dist, speed)});
        const float pct = race.racer(0).percent;
        if (prev_pct < start_pct && pct >= start_pct) ++crossings;
        if (prev_pct > 90 && pct < 10 && start_pct < pct) ++crossings;
        prev_pct = pct;
        for (const RaceEvent& e : race.take_events()) log.push_back(e);
    }
    const RacerStatus& r = race.racer(0);
    check(race.state() == RaceState::Finished && r.finished && r.finish_place == 1, "2 Runden: im Ziel als Erster");
    check(crossings == 3,
          "2 Runden auf dem Rundkurs brauchen 3 Überfahrten der Startlinie (" + std::to_string(crossings) + ")");
    check(count(log, RaceEventType::LapCompleted) == 2 && r.lap_times.size() == 2, "2 Rundenereignisse");
    const double lap = route.length() / speed;
    check(r.lap_times.size() == 2 && std::fabs(r.lap_times[1] - lap) < 0.2,
          fmt("Rundenzeit Runde 2 %.2f s (erwartet %.2f s)", r.lap_times.empty() ? 0 : r.lap_times.back(), lap));
    // Checkpoints: je Runde Split 1, Split 2 und das Ziel (Grenze + Runde * 5): 1, 2, 5, 6, 7, 10.
    check(count(log, RaceEventType::Checkpoint) == 6 && r.max_checkpoint == 10,
          "Checkpoints: " + std::to_string(count(log, RaceEventType::Checkpoint)) + ", höchster " +
              std::to_string(r.max_checkpoint));
    check(r.display_lap(2) == 2 && !r.wrong_way, "Anzeige Runde 2/2, keine Falschfahrt");
}

NFSU_TEST_DATA(race_backward_crossing_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{3, false, false});
    race.add_racer("Spieler", true);
    const Route& route = race.route();
    const float line = race.boundaries()[race.start_index()] * 0.01f * route.length();
    std::vector<RaceEvent> log;
    run_countdown(race, {state_at(route, line - 30, 0)}, log);
    auto drive_to = [&](float from, float to) {
        const int steps = 60;
        for (int i = 1; i <= steps; ++i) {
            const float x = from + (to - from) * float(i) / steps;
            race.update(1.0f / 30.0f, {state_at(route, x, 0)});
        }
        for (const RaceEvent& e : race.take_events()) log.push_back(e);
    };
    drive_to(line - 30, line + 20);  // Start: Runde -1 -> 0
    const int lap_after_start = race.racer(0).lap;
    drive_to(line + 20, line + route.length() + 20);  // eine Runde: 0 -> 1
    const int laps_events = count(log, RaceEventType::LapCompleted);
    drive_to(line + route.length() + 20, line + route.length() - 20);  // rückwärts zurück über die Linie: 1 -> 0
    const int lap_back = race.racer(0).lap;
    drive_to(line + route.length() - 20, line + route.length() + 20);  // wieder vorwärts: 0 -> 1, kein neues max
    const RacerStatus& r = race.racer(0);
    check(lap_after_start == 0,
          "erste Überfahrt der Startlinie: Runde " + std::to_string(lap_after_start) + " (erwartet 0)");
    check(laps_events == 1 && lap_back == 0 && r.lap == 1 && r.max_lap == 1,
          "Rückwärts über die Linie: Runde " + std::to_string(lap_back) + ", danach " + std::to_string(r.lap) +
              ", max " + std::to_string(r.max_lap));
    check(count(log, RaceEventType::LapCompleted) == 1, "kein doppeltes Rundenereignis nach Rückwärtsfahrt");
}

NFSU_TEST_DATA(race_jump_not_counted_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{2, false, false});
    race.add_racer("Spieler", true);
    const Route& route = race.route();
    std::vector<RaceEvent> log;
    run_countdown(race, {state_at(route, route.length() * 0.8f, 0)}, log);
    // 0x433650 verwirft eine Überfahrt nur, wenn der neue Wert mehr als 25 % (0x6ccb18) hinter der Grenze liegt.
    // Sprung von 80 % auf 30 %: ohne diese Regel wäre es eine Überfahrt der Startlinie (vorher -20 %, nachher +30 %).
    race.update(1.0f / 30.0f, {state_at(route, route.length() * 0.3f, 0)});
    check(race.racer(0).lap == -1,
          "Sprung 80 % -> 30 % über die Linie zählt nicht (Runde " + std::to_string(race.racer(0).lap) + ")");
    // Sprung von 80 % auf 2 % liegt im Fenster und zählt wie im Spiel.
    Race race2(d, RaceConfig{2, false, false});
    race2.add_racer("Spieler", true);
    run_countdown(race2, {state_at(route, route.length() * 0.8f, 0)}, log);
    race2.update(1.0f / 30.0f, {state_at(route, route.length() * 0.02f, 0)});
    check(race2.racer(0).lap == 0,
          "Sprung 80 % -> 2 % zählt wie im Spiel (Runde " + std::to_string(race2.racer(0).lap) + ")");
}

NFSU_TEST(race_sprint_synthetic) {
    const TrackData d = straight_track();
    Race race(d, RaceConfig{3, false, true});
    check(race.lap_target() == 1, "Sprint: Rundenziel 1 trotz 3 (0x434270)");
    const std::vector<float>& b = race.boundaries();
    // Ohne Marker: Start 5 %, Splits +33 / +66, Ziel Start + 95 = 100 % (0x434810).
    check(b.size() == 4 && b[0] == 5 && b[1] == 38 && b[2] == 71 && b[race.finish_index()] == 100,
          "Sprint ohne Marker: Grenzen 5 / 38 / 71 / 100 %");
    const std::vector<StartPose> grid = race.grid(4);
    // Rückfall-Aufstellung: 100 m, 100 m, 117 m, 117 m, seitlich +3 / -3 entlang (ty, -tx) = (0, -1).
    check(grid.size() == 4 && std::fabs(grid[0].position.x - 100) < 0.01f &&
              std::fabs(grid[0].position.y + 3) < 0.01f && std::fabs(grid[1].position.y - 3) < 0.01f &&
              std::fabs(grid[3].position.x - 117) < 0.01f,
          "Rückfall-Startaufstellung 100 + 17 * (k / 2), seitlich +-3");
    race.add_racer("Spieler", true);
    std::vector<RaceEvent> log;
    run_countdown(race, {state_at(race.route(), 0, 0)}, log);
    check(race.racer(0).lap == 0, "Sprint beginnt bei GO mit Runde 0 (0x434b50)");
    float x = 0;
    for (int i = 0; i < 2000 && race.state() == RaceState::Running; ++i) {
        x += 1.0f;
        VehicleState s;
        s.position = {x, 0, 0};
        s.velocity = {30, 0, 0};
        race.update(1.0f / 30.0f, {s});
        for (const RaceEvent& e : race.take_events()) log.push_back(e);
    }
    check(race.racer(0).finished && count(log, RaceEventType::LapCompleted) == 1,
          fmt("Sprint: im Ziel bei x = %.0f m", x));
}

NFSU_TEST_DATA(race_wrong_way_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{2, false, false});
    race.add_racer("Spieler", true);
    const Route& route = race.route();
    std::vector<RaceEvent> log;
    float dist = 1500.0f;
    run_countdown(race, {state_at(route, dist, 0)}, log);
    // Gegen die Route mit 15 m/s (rund 34 mph, über 10 mph).
    for (int i = 0; i < 30; ++i) {
        dist -= 0.5f;
        VehicleState s = state_at(route, dist, 15.0f);
        s.forward = s.forward * -1.0f;
        s.velocity = s.velocity * -1.0f;
        race.update(1.0f / 30.0f, {s});
    }
    log = race.take_events();
    check(race.racer(0).wrong_way && count(log, RaceEventType::WrongWayOn) == 1, "Falschfahrt erkannt");
    // Langsam (unter 10 mph) bleibt sie bestehen.
    VehicleState slow = state_at(route, dist, 1.0f);
    slow.forward = slow.forward * -1.0f;
    slow.velocity = slow.velocity * -1.0f;
    race.update(1.0f / 30.0f, {slow});
    check(race.racer(0).wrong_way, "Falschfahrt bleibt bei langsamer Fahrt");
    // Umgedreht: vorbei.
    race.update(1.0f / 30.0f, {state_at(route, dist, 15.0f)});
    check(!race.racer(0).wrong_way && count(race.take_events(), RaceEventType::WrongWayOff) == 1,
          "Falschfahrt endet nach dem Wenden");
}

NFSU_TEST_DATA(race_ranking_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{2, false, false});
    race.add_racer("A", true);
    race.add_racer("B", false);
    const Route& route = race.route();
    const std::vector<StartPose> grid = race.grid(2);
    float da = route.project(grid[1].position).distance;  // A startet hinten
    float db = route.project(grid[0].position).distance;
    std::vector<RaceEvent> log;
    run_countdown(race, {state_at(route, da, 0), state_at(route, db, 0)}, log);
    for (int i = 0; i < 30 * 60; ++i) {
        da += 45.0f / 30.0f;
        db += 40.0f / 30.0f;
        race.update(1.0f / 30.0f, {state_at(route, da, 45), state_at(route, db, 40)});
    }
    const std::vector<int> order = race.standings();
    check(order.size() == 2 && order[0] == 0 && race.racer(0).position == 1 && race.racer(1).position == 2,
          fmt("Platzierung nach Fortschritt: A %.3f vor B %.3f", race.racer(0).progress, race.racer(1).progress));
}

NFSU_TEST_DATA(race_reset_pose_1001) {
    const TrackData d = load_1001(game_dir);
    const FlatGround ground(12.0f);
    Race race(d, RaceConfig{2, false, false}, &ground);
    const Route& route = race.route();
    VehicleState lost = state_at(route, 2000.0f, 0);
    lost.position = lost.position + lateral_axis(route.at(2000.0f).tangent) * 40.0f;
    const StartPose p = race.reset_pose({lost.position, 2000.0f});
    const RouteSample s = route.project(p.position);
    check(s.off_route < 0.01f && p.position.z == 12.0f &&
              angle_diff(p.heading, std::atan2(s.tangent.y, s.tangent.x)) < 0.6f,
          fmt("Zurücksetzen auf einen Routenknoten (%.1f m daneben), Boden z = %.1f", s.off_route, p.position.z));
}

// Verlorene KI: wants_reset erst nach lost_time, request_reset sperrt Wiederholungen, nach dem Umsetzen ist Ruhe.
NFSU_TEST_DATA(race_ai_lost_reset_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{2, false, false});
    race.add_racer("KI", false);
    const Route& route = race.route();
    AiDriver ai(route, AiSettings{}, &d);
    VehicleState distant = state_at(route, 2000.0f, 0);
    distant.position = distant.position + lateral_axis(route.at(2000.0f).tangent) * 40.0f;
    const float dt = 1.0f / 30.0f;
    bool early = false;
    for (int i = 0; i < 20; ++i) {
        ai.update(distant, dt, true);
        early = early || ai.wants_reset();
    }
    for (int i = 0; i < 20; ++i) ai.update(distant, dt, true);
    const bool lost = ai.wants_reset();
    race.update(dt, {distant});
    const bool first = race.request_reset(0, distant);
    const bool second = race.request_reset(0, distant);
    const std::vector<RaceEvent> ev = race.take_events();
    check(!early && lost && first && !second && count(ev, RaceEventType::Reset) == 1,
          "verlorene KI: Meldung nach 1 s, ein Reset, Wiederholung gesperrt");
    KinematicCar car;
    for (const RaceEvent& e : ev)
        if (e.type == RaceEventType::Reset) car.place({e.pose.position.x, e.pose.position.y, 100.0f}, e.pose.heading);
    ai.notify_reset();
    for (int i = 0; i < 60; ++i) ai.update(car.state(), dt, true);
    check(!ai.wants_reset(), "nach dem Umsetzen auf die Route ist die KI nicht mehr verloren");
}

NFSU_TEST(race_ai_steer_sign) {
    KinematicCar car({0, 0, 0}, 0.0f);
    DriveControls c;
    c.throttle = 1;
    c.steer = 1;
    for (int i = 0; i < 30; ++i) car.step(c, 1.0f / 30.0f);
    check(car.heading() > 0.05f && car.state().position.y > 0,
          fmt("steer > 0 vergrößert den Kurswinkel (%.3f rad)", car.heading()));
}

NFSU_TEST_DATA(race_ai_lap_1001) {
    const TrackData d = load_1001(game_dir);
    Race race(d, RaceConfig{1, false, false});
    const std::vector<StartPose> grid = race.grid(2);
    const Route& route = race.route();
    std::vector<KinematicCar> cars;
    std::vector<AiDriver> drivers;
    for (int k = 0; k < 2; ++k) {
        race.add_racer("KI " + std::to_string(k), false);
        // z = 100 m wie state_at: über den z-Grenzen der Zonen, das Einspurmodell kennt keinen Boden.
        cars.emplace_back(Vec3{grid[k].position.x, grid[k].position.y, 100.0f}, grid[k].heading);
        AiSettings s;
        s.lane_offset = k == 0 ? 1.5f : -1.5f;
        drivers.emplace_back(route, s, &d);
    }
    std::vector<RaceEvent> log;
    race.start();
    const float dt = 1.0f / 30.0f;
    float worst_off = 0;
    int resets = 0;
    double t = 0;
    for (; t < 600 && race.state() != RaceState::Finished; t += dt) {
        std::vector<VehicleState> states;
        states.reserve(cars.size());
        for (const KinematicCar& c : cars) states.push_back(c.state());
        race.update(dt, states);
        for (const RaceEvent& e : race.take_events())
            if (e.type == RaceEventType::Reset) {
                const VehicleState was = cars[e.racer].state();
                std::printf("     Reset %d durch Zonentyp %d bei %.1f, %.1f (Fortschritt %.2f %%)\n", e.racer, e.value,
                            was.position.x, was.position.y, race.racer(e.racer).percent);
                cars[e.racer].place(e.pose.position, e.pose.heading);
                drivers[e.racer].notify_reset();
                ++resets;
            }
        for (size_t k = 0; k < cars.size(); ++k) {
            const DriveControls c = drivers[k].update(cars[k].state(), dt, race.state() == RaceState::Running);
            cars[k].step(c, dt);
            worst_off = std::fmax(worst_off, race.racer(k).sample.off_route);
        }
    }
    check(race.state() == RaceState::Finished,
          fmt("KI: beide im Ziel nach %.1f s (1 Runde, %.0f m)", t, route.length()));
    check(worst_off < 15.0f && resets == 0,
          fmt("KI: höchstens %.1f m neben der Route, %.0f Rücksetzungen", worst_off, resets));
    if (race.racer(0).finished)
        check(race.racer(0).lap_times.size() == 1, fmt("KI: Rundenzeit %.1f s", race.racer(0).lap_times[0]));
}

// Alle Rundkurse und Sprints in beiden Richtungen: Fahrt genau auf der Route ab Startplatz 1 bis ins Ziel.
// Rücksetzzonen sind aus: Die Route schneidet an Kreuzungen deren Ecken (im Spiel hinter Absperrungen).
NFSU_TEST_DATA(race_all_tracks_drive) {
    for (const TrackInfo& info : load_infos(game_dir)) {
        const bool race_track = (info.id >= 1001 && info.id <= 1008) || (info.id >= 1102 && info.id <= 1109);
        const std::string path = path_join(game_dir, info.trackb_path());
        if (!race_track || !file_exists(path)) continue;
        const TrackData d = load_track_data(ChunkFile::load(path));
        for (int rev = 0; rev < 2; ++rev) {
            RaceConfig config = RaceConfig::for_track(info, 2, rev != 0);
            config.zone_resets = false;
            Race race(d, config);
            race.add_racer("Spieler", true);
            const Route& route = race.route();
            const StartPose start = race.grid(1)[0];
            float dist = route.project(start.position).distance;
            std::vector<RaceEvent> log;
            run_countdown(race, {state_at(route, dist, 0)}, log);
            const float speed = 50.0f, dt = 1.0f / 20.0f;
            double t = 0;
            for (; t < 3.5 * route.length() / speed && race.state() == RaceState::Running; t += dt) {
                dist += speed * dt;
                race.update(dt, {state_at(route, dist, speed)});
                for (const RaceEvent& e : race.take_events()) {
                    if (e.type == RaceEventType::Reset) {
                        const Vec3 p = state_at(route, dist, speed).position;
                        std::printf("     Reset Typ %d bei %.1f %% (%.1f, %.1f)\n", e.value, race.racer(0).percent, p.x,
                                    p.y);
                    }
                    log.push_back(e);
                }
            }
            const RacerStatus& r = race.racer(0);
            std::string bounds;
            for (float b : race.boundaries()) bounds += fmt(" %.1f", b);
            for (const RaceEvent& e : log)
                if (e.type == RaceEventType::Reset || e.type == RaceEventType::WrongWayOn)
                    bounds += std::string(e.type == RaceEventType::Reset ? " [Reset" : " [Falsch") +
                              fmt(" Typ %.0f bei %.1f s, %.1f %%]", e.value, e.time, r.percent);
            bounds +=
                " Runden " + std::to_string(count(log, RaceEventType::LapCompleted)) + (r.finished ? " Ziel" : "");
            check(r.finished && count(log, RaceEventType::LapCompleted) == race.lap_target() && !r.wrong_way &&
                      count(log, RaceEventType::Reset) == 0,
                  "TRACKB" + std::to_string(info.id) + (rev ? " rückwärts" : " vorwärts") + ": " +
                      std::to_string(race.lap_target()) + " Runde(n)" + fmt(" in %.1f s, Grenzen", t) + bounds + " %");
        }
    }
}

// KI auf allen Rundkursen und Sprints (vorwärts): kommt ins Ziel, höchstens ein Reset. Auf TRACKB1107 führt die Route
// mitten durch die Rücksetzzone 20 (Knoten 54); ohne Kollision und Straßennetz bleibt dort ein Reset (offen, siehe
// Doku).
NFSU_TEST_DATA(race_ai_all_tracks) {
    for (const TrackInfo& info : load_infos(game_dir)) {
        const bool race_track = (info.id >= 1001 && info.id <= 1008) || (info.id >= 1102 && info.id <= 1109);
        const std::string path = path_join(game_dir, info.trackb_path());
        if (!race_track || !file_exists(path)) continue;
        const TrackData d = load_track_data(ChunkFile::load(path));
        Race race(d, RaceConfig::for_track(info, 1, false));
        race.add_racer("KI", false);
        const StartPose start = race.grid(1)[0];
        KinematicCar car(Vec3{start.position.x, start.position.y, 100.0f}, start.heading);  // z wie state_at
        AiSettings settings;
        settings.lane_offset = (info.id % 2) ? 1.5f : -1.5f;  // beide Spuren abwechselnd prüfen
        AiDriver ai(race.route(), settings, &d);
        race.start();
        const float dt = 1.0f / 20.0f;
        double t = 0;
        float worst = 0;
        int resets = 0, lost = 0;
        for (; t < 900 && race.state() != RaceState::Finished; t += dt) {
            race.update(dt, {car.state()});
            for (const RaceEvent& e : race.take_events())
                if (e.type == RaceEventType::Reset) {
                    if (resets < 3) {
                        const VehicleState was = car.state();
                        std::printf(
                            "     KI %d: Reset Zonentyp %d bei (%.1f, %.1f), %.1f %%, Ausweichen %.0f m, nach (%.1f, "
                            "%.1f)\n",
                            int(info.id), e.value, was.position.x, was.position.y, race.racer(0).percent,
                            ai.avoid_offset(race.racer(0).sample.distance), e.pose.position.x, e.pose.position.y);
                    }
                    car.place(e.pose.position, e.pose.heading);
                    ai.notify_reset();
                    ++resets;
                }
            car.step(ai.update(car.state(), dt, race.state() == RaceState::Running), dt);
            worst = std::fmax(worst, race.racer(0).sample.off_route);
            // Verlorene KI auf die Route setzen lassen.
            if (ai.wants_reset() && race.request_reset(0, car.state())) ++lost;
        }
        check(race.state() == RaceState::Finished && resets <= 1 + lost && lost <= 1,
              "KI TRACKB" + std::to_string(info.id) +
                  fmt(": %.1f s für %.0f m, höchstens %.1f m neben der Route", t, race.route().length(), worst) + ", " +
                  std::to_string(resets) + " Rücksetzungen, davon " + std::to_string(lost) + " wegen verloren");
    }
}

NFSU_TEST_DATA(race_career_events) {
    const std::string path = path_join(game_dir, "FrontEnd/FrontB.lzc");
    const std::vector<CareerEvent> events = load_career_events(ChunkFile::load(path));
    const std::vector<TrackInfo> infos = load_infos(game_dir);
    // assets.md: 116 EventDesc-Zeilen.
    check(events.size() == 116, "FrontB: " + std::to_string(events.size()) + " Karriere-Events (erwartet 116)");
    int bad_track = 0, stages = 0;
    for (const CareerEvent& e : events)
        for (const CareerStage& s : e.stages) {
            ++stages;
            if (!find_track(infos, s.track)) ++bad_track;
        }
    check(stages > 0 && bad_track == 0, std::to_string(stages) + " Etappen, Strecken-ids alle in der Streckenliste (" +
                                            std::to_string(bad_track) + " fehlen)");
    // ids nicht lückenlos: 0..113 ohne 85, dazu 120..122 (Spezifikation .local/career-spec.md 0.1).
    check(!find_career_event(events, 85) && find_career_event(events, 113) && find_career_event(events, 122) &&
              !find_career_event(events, 114),
          "Event-ids: 85 und 114..119 fehlen, 113 und 120..122 da");
    // Werte aus Caliko06 census/career_oracle.json bzw. race_setup.md (Event 6 Rookie Tournament, Event 7 Time-Trial).
    const CareerEvent* e6 = find_career_event(events, 6);
    check(e6 && e6->kind == 1 && e6->stages.size() == 3 && e6->stages[0].track == 1003 && !e6->stages[0].reverse &&
              e6->stages[1].track == 1003 && e6->stages[1].reverse && e6->stages[2].track == 1006,
          "Event 6: Turnier mit 1003 vorwärts, 1003 rückwärts, 1006");
    const CareerEvent* e7 = find_career_event(events, 7);
    check(e7 && e7->mode == 4 && e7->time_limit[0] == 115 && e7->time_limit[1] == 105 && e7->time_limit[2] == 95,
          "Event 7: Time-Trial, Zeitlimit 115/105/95");
    const CareerEvent* e0 = find_career_event(events, 0);
    check(e0 && e0->forced_car == 0xffaad92a && e0->start_position == 2, "Event 0: erzwungenes Auto, Startplatz 2");
    int with_prereq = 0;
    for (const CareerEvent& e : events) with_prereq += !e.prerequisites.empty();
    check(with_prereq > 90, std::to_string(with_prereq) + " Events mit Voraussetzungen");
}
