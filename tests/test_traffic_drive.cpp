// Verkehr (docs/module-traffic.md): Logik ohne Grafik. Spurpfad, Startaufstellung, Neu-Setzen, Verhalten vor
// Hindernissen und nach einem Treffer.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/road_network.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/career_race.h"
#include "game/lane_path.h"
#include "game/race.h"
#include "game/race_simulation.h"
#include "game/traffic.h"
#include "physics/car_info.h"
#include "physics/track_collision.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

// Alles, was ein Verkehr auf einer Strecke braucht.
struct Env {
    std::vector<TrackInfo> tracks;
    TrackInfo info;
    TrackData data;
    std::unique_ptr<TrackCollision> collision;
    std::unique_ptr<Race> race;
    RoadNetwork network;
    std::vector<CarInfo> cars;
    std::vector<TrafficKind> kinds;

    Env(const std::string& game_dir, int track, bool reverse = false) {
        const ChunkFile globalb = ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
        tracks = load_track_infos(globalb);
        info = *find_track(tracks, track);
        cars = load_car_infos(globalb);
        kinds = traffic_kinds(load_car_types(globalb), track);
        const ChunkFile trackb = ChunkFile::load(path_join(game_dir, info.trackb_path()));
        data = load_track_data(trackb);
        collision = std::make_unique<TrackCollision>(TrackCollision::load(trackb));
        network = load_road_network(trackb);
        race = std::make_unique<Race>(data, RaceConfig::for_track(info, 1, reverse), collision.get());
    }

    // Rennautos am Start.
    std::vector<TrafficRacer> grid() const {
        std::vector<TrafficRacer> out;
        for (const StartPose& p : race->grid(4)) {
            TrafficRacer r;
            r.position = p.position;
            r.route_distance = race->route().project(p.position).distance;
            out.push_back(r);
        }
        return out;
    }

    std::unique_ptr<Traffic> make(int level, uint32_t seed = 7) const {
        const std::vector<TrafficRacer> start = grid();
        TrafficSetup setup;
        setup.level = level;
        setup.reverse = race->config().reverse;
        setup.seed = seed;
        setup.start_distance = start[0].route_distance;
        return std::make_unique<Traffic>(network, data.zones, info, race->route(), *collision, kinds, cars, setup,
                                         start);
    }
};

std::string f1(float v) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.1f", v);
    return buf;
}

// Erste lange Straßensektion mit mindestens bzw. genau so vielen Spuren auf Seite 0.
const RoadSection* long_section(const RoadNetwork& net, int lanes, bool exact, int nodes) {
    for (const RoadSection& s : net.sections) {
        if (s.id >= 99 || int(s.nodes.size()) < nodes) continue;
        int have = 0;
        for (int l = 0; l < kTrafficLanes; ++l) have += s.has_lane(0, l);
        if (exact ? have == lanes : have >= lanes) return &s;
    }
    return nullptr;
}

int first_lane(const RoadSection& s) {
    for (int l = 0; l < kTrafficLanes; ++l)
        if (s.has_lane(0, l)) return l;
    return 0;
}

}  // namespace

NFSU_TEST(traffic_level_rules) {
    check(race_traffic_level(2, false, -1) == 2 && race_traffic_level(0, false, -1) == 0 &&
              race_traffic_level(7, false, -1) == 0,
          "Stufe aus dem Event: 1 bis 3 unverändert, sonst 0");
    check(race_traffic_level(3, true, -1) == 0 && race_traffic_level(3, true, 3) == 0,
          "Drift ohne Verkehr, auch mit -traffic");
    check(race_traffic_level(2, false, 3) == 3 && race_traffic_level(2, false, 0) == 0, "-traffic geht vor dem Event");
    check(kQuickRaceTraffic == 1, "Schnellrennen: leichter Verkehr");
    check(traffic_district(1001) == 0 && traffic_district(1305) == 0 && traffic_district(30) == 2, "Bezirke");
}

NFSU_TEST_DATA(traffic_level_per_race) {
    // Karriere: die Stufe kommt aus dem Event.
    const std::vector<CareerEvent> events =
        load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    int equal = 0, total = 0;
    for (const CareerEvent& e : events) {
        if (e.stages.empty()) continue;
        const CareerRun run(e, 1, career_entrants(e, "MIATA", {}));
        ++total;
        equal += career_race_setup(run, {}).traffic_level == (e.mode == 3 ? 0 : int(e.traffic_level));
    }
    check(total == 116 && equal == total, "Karriere: Stufe aus +0x134 (" + std::to_string(equal) + ")");

    RaceSetup setup;
    setup.track_id = 1001;
    setup.opponent_cars = {"FOCUS"};
    check(!RaceSimulation(game_dir, setup).traffic(), "ohne Angabe kein Verkehr (wie bisher)");
    setup.traffic_level = 2;
    {
        const RaceSimulation sim(game_dir, setup);
        const int cars = sim.traffic() ? int(sim.traffic()->size()) : 0;
        // Street rules: a car that finds no place in 100 tries does not exist (0x598fb0), as in free_run_traffic.
        check(cars >= 10 && cars <= 12, "level 2 on 1001: " + std::to_string(cars) + " of 12 cars have a place");
    }
    setup.traffic_cars = false;
    check(!RaceSimulation(game_dir, setup).traffic(), "traffic = off: keine Autos");
    setup.traffic_cars = true;
    setup.mode = DriveMode::Drift;
    setup.track_id = 1301;
    check(!RaceSimulation(game_dir, setup).traffic(), "Drift ohne Verkehr");
}

NFSU_TEST_DATA(traffic_lane_path) {
    const Env env(game_dir, 1006);
    // Rechtsverkehr: Spuren in Knotenrichtung liegen rechts vom Knoten, die Gegenspuren links.
    int right = 0, total = 0;
    for (const RoadSection& s : env.network.sections)
        for (const RoadNode& node : s.nodes)
            for (int side = 0; side < 2; ++side)
                for (int lane = 0; lane < kTrafficLanes; ++lane) {
                    if (!s.has_lane(side, lane) || std::hypot(node.forward.x, node.forward.y) < 0.5f) continue;
                    const Vec3 d = node.lane_point(side, lane) - node.position;
                    const float cross_z = node.forward.x * d.y - node.forward.y * d.x;  // > 0: links
                    ++total;
                    right += side == 0 ? cross_z < 0 : cross_z > 0;
                }
    check(total > 500 && right * 10 > total * 9,
          "1006: " + std::to_string(right) + " von " + std::to_string(total) + " Spurpunkten rechts der Fahrt");

    // Die Straßen von 1006 bilden Schleifen: über 3 km ohne Ende und ohne Sprünge an den Abzweigen.
    float best = 0, worst_step = 0;
    TrafficRandom random(3);
    for (size_t s = 0; s < env.network.sections.size() && best < 3000; ++s) {
        const RoadSection& sec = env.network.sections[s];
        if (sec.id >= 99 || !sec.has_side(0)) continue;
        LanePath path(env.network, int(s), 0, 0, first_lane(sec));
        float walked = 0;
        Vec3 last = path.position();
        while (walked < 3200 && path.advance(1.0f, &random)) {
            const Vec3 p = path.position();
            worst_step = (std::max)(worst_step, std::hypot(p.x - last.x, p.y - last.y));
            last = p;
            walked += 1;
        }
        best = (std::max)(best, walked);
    }
    check(best > 3000, "1006: Spurpfad " + f1(best) + " m weit");
    check(worst_step < 2.5f, "1006: größter Schritt je Meter " + f1(worst_step) + " m");
}

NFSU_TEST_DATA(traffic_start_grid) {
    for (const int track : {1001, 1102, 1202}) {
        const Env env(game_dir, track);
        check(env.make(0)->size() == 0, std::to_string(track) + ": Stufe 0 ohne Verkehr");
        const std::unique_ptr<Traffic> t = env.make(3);
        const int table = static_cast<unsigned char>(env.info.traffic_count[6]);
        check(t->size() > 0 && int(t->size()) <= table,
              std::to_string(track) + ": " + std::to_string(t->size()) + " von " + std::to_string(table) + " Autos");
        const float start = env.grid()[0].route_distance;
        float nearest_start = 1e9f, nearest_pair = 1e9f;
        int forbidden = 0, same_side = 0;
        for (size_t i = 0; i < t->size(); ++i) {
            const TrafficCar& c = t->car(i);
            same_side += c.path.side() == t->race_side();
            if (c.spawn_point >= 0) continue;
            nearest_start =
                (std::min)(nearest_start, std::fabs(env.race->route().wrap_distance(c.route_distance, start)));
            for (size_t k = 0; k < i; ++k)
                if (t->car(k).spawn_point < 0)
                    nearest_pair = (std::min)(nearest_pair, std::fabs(env.race->route().wrap_distance(
                                                                c.route_distance, t->car(k).route_distance)));
            forbidden += !c.path.section().nodes[size_t(c.path.node())].traffic_allowed(c.path.side());
        }
        if (!env.info.traffic_no_start_gap[0])
            check(nearest_start >= env.info.traffic_start_gap[0] - 0.5f,
                  std::to_string(track) + ": nächstes Auto " + f1(nearest_start) + " m vom Start");
        check(nearest_pair >= env.info.traffic_spacing[0] - 0.5f,
              std::to_string(track) + ": Abstand untereinander mindestens " + f1(nearest_pair) + " m");
        check(forbidden == 0, std::to_string(track) + ": nur erlaubte Knoten");
        std::printf("     %d: %d von %u in Rennrichtung\n", track, same_side, unsigned(t->size()));

        const std::unique_ptr<Traffic> again = env.make(3);
        bool equal = again->size() == t->size();
        for (size_t i = 0; equal && i < t->size(); ++i)
            equal = again->car(i).kind == t->car(i).kind && again->car(i).paint == t->car(i).paint &&
                    again->car(i).route_distance == t->car(i).route_distance;
        check(equal, std::to_string(track) + ": gleicher Startwert, gleiche Aufstellung");
    }
}

// Ein Spieler gleitet über die Route; der Verkehr wird so neu gesetzt, wie das Original es tut.
NFSU_TEST_DATA(traffic_recycles_around_player) {
    for (const int track : {1001, 1006, 1102}) {
        const Env env(game_dir, track);
        const std::unique_ptr<Traffic> t = env.make(2);
        const Route& route = env.race->route();
        std::vector<TrafficRacer> racers = {env.grid()[0]};
        std::vector<Vec3> last(t->size());
        for (size_t i = 0; i < t->size(); ++i) last[i] = t->car(i).vehicle->position();
        float distance = racers[0].route_distance;
        const float speed = 30.0f, dt = 1.0f / 60.0f;
        int route_moves = 0, close_moves = 0, ambient_moves = 0, bad_ambient = 0, too_fast = 0, off_ground = 0,
            seen_near = 0;
        const int steps = int((std::min)(route.length(), 4500.0f) / speed / dt);
        for (int s = 0; s < steps; ++s) {
            distance += speed * dt;
            const RouteSample at = route.smooth_at(distance);
            Vec3 p = at.point;
            env.collision->ground_height_at(p.x, p.y, p.z);
            racers[0].position = p;
            racers[0].velocity = at.tangent * speed;
            racers[0].route_distance = at.distance;
            t->step(dt, racers, true);
            for (size_t i = 0; i < t->size(); ++i) {
                const TrafficCar& c = t->car(i);
                const Vec3 now = c.vehicle->position();
                const bool jumped = std::hypot(now.x - last[i].x, now.y - last[i].y) > 12.0f;
                last[i] = now;
                if (c.state != TrafficState::Driving) continue;
                too_fast += c.speed > 20.5f;
                if (s % 60 == 0) {
                    SurfaceHit hit;
                    off_ground += !env.collision->surface_at(now.x, now.y, now.z + 2.0f, hit) || now.z - hit.height > 3;
                    seen_near += std::hypot(now.x - p.x, now.y - p.y) < 100.0f;
                }
                if (!jumped) continue;
                if (c.spawn_point >= 0) {
                    ++ambient_moves;
                    const TrafficSpawnPoint& sp = t->network().spawn_points[size_t(c.spawn_point)];
                    bad_ambient += !sp.usable(2, 0, c.path.side());
                } else {
                    ++route_moves;
                    close_moves += std::fabs(route.wrap_distance(c.route_distance, at.distance)) < 245.0f;
                }
            }
        }
        const std::string id = std::to_string(track);
        std::printf(
            "     %s: %u Autos, %d über die Route neu gesetzt, %d an Spawnpunkten, %d mal ein Auto unter 100 m\n",
            id.c_str(), unsigned(t->size()), route_moves, ambient_moves, seen_near);
        check(route_moves + ambient_moves > 0,
              id + ": Verkehr wird neu gesetzt (" + std::to_string(t->teleports()) + ")");
        check(close_moves == 0, id + ": über die Route erst ab 250 m (näher: " + std::to_string(close_moves) + ")");
        check(bad_ambient == 0, id + ": Spawnpunkte nur, wenn erlaubt");
        check(too_fast == 0, id + ": nie schneller als das Spurtempo (" + std::to_string(too_fast) + ")");
        check(off_ground == 0, id + ": Autos stehen auf dem Boden (" + std::to_string(off_ground) + " daneben)");
        check(seen_near > 10, id + ": der Spieler begegnet dem Verkehr");
    }
}

NFSU_TEST_DATA(traffic_stops_or_passes_obstacle) {
    const Env env(game_dir, 1202);
    const float dt = 1.0f / 60.0f;
    const RoadSection* wide = long_section(env.network, 3, false, 40);
    check(wide != nullptr, "1202 hat eine lange Straße mit drei Spuren");
    if (!wide) return;
    const std::unique_ptr<Traffic> t = env.make(2);
    const int lane = first_lane(*wide) + 1;
    t->put(0, wide->id, 2, 0, lane, 18.0f);
    // Stehendes Rennauto rund 80 m weiter auf derselben Spur.
    LanePath ahead(env.network, env.network.section_index[size_t(wide->id)], 2, 0, lane);
    ahead.advance(80.0f);
    const Vec3 dir = ahead.direction();
    Vehicle obstacle(find_car_info(env.cars, "RX7"), *env.collision);
    obstacle.reset(ahead.position(), std::atan2(dir.y, dir.x));
    TrafficRacer racer;
    racer.position = obstacle.position();
    const float d = env.race->route().project(obstacle.position()).distance;
    racer.route_distance = d;
    bool touched = false, changed = false;
    float travelled = 0;
    Vec3 last = t->car(0).vehicle->position();
    for (int s = 0; s < 60 * 8; ++s) {
        t->step(dt, {racer}, true);
        touched = t->collide(obstacle, HitBy::Player) || touched;
        if (t->car(0).state != TrafficState::Driving) break;
        changed = changed || t->car(0).path.lane() != lane;
        const Vec3 now = t->car(0).vehicle->position();
        travelled += std::hypot(now.x - last.x, now.y - last.y);
        last = now;
    }
    check(!touched, "kein Auffahren auf das stehende Auto");
    check(changed || t->car(0).speed < 0.5f, "Spurwechsel oder Halt (Weg " + f1(travelled) + " m)");
    check(travelled > 30, "es fährt bis in die Nähe (" + f1(travelled) + " m)");
}

NFSU_TEST_DATA(traffic_hit_gets_physics) {
    const Env env(game_dir, 1202);
    const float dt = 1.0f / 60.0f;
    const RoadSection* wide = long_section(env.network, 2, false, 40);
    check(wide != nullptr, "1202 hat eine lange Straße");
    if (!wide) return;
    const std::unique_ptr<Traffic> t = env.make(2);
    const int lane = first_lane(*wide);
    t->put(0, wide->id, 5, 0, lane, 15.0f);
    // Ein Rennauto steht direkt davor.
    LanePath ahead(env.network, env.network.section_index[size_t(wide->id)], 5, 0, lane);
    ahead.advance(6.0f);
    const Vec3 dir = ahead.direction();
    Vehicle racer_car(find_car_info(env.cars, "RX7"), *env.collision);
    racer_car.reset(ahead.position(), std::atan2(dir.y, dir.x));
    TrafficRacer racer;
    racer.position = racer_car.position();
    racer.route_distance = env.race->route().project(racer_car.position()).distance;
    float impulse = 0;
    bool hit = false;
    for (int s = 0; s < 120 && !hit; ++s) {
        t->step(dt, {racer}, true);
        hit = t->collide(racer_car, HitBy::Player, &impulse);
    }
    check(hit && impulse > 0 && t->car(0).state == TrafficState::Hit && t->hits() == 1,
          "Treffer: Stoß " + f1(impulse) + ", das Auto bekommt Fahrphysik");
    check(racer_car.speed() > 1.0f, "der Stoß schiebt das Rennauto an (" + f1(racer_car.speed()) + " m/s)");
    constexpr bool kRunning = true;
    t->step(dt, {racer}, kRunning);
    check(t->car(0).vehicle->mover() == Mover::Full, "hit by the player: full physics");
    for (int s = 0; s < 60 * 10; ++s) t->step(dt, {racer}, kRunning);
    check(t->car(0).state == TrafficState::Hit && t->car(0).vehicle->speed() < 1.0f,
          "nach 10 s steht das getroffene Auto (" + f1(t->car(0).vehicle->speed()) + " m/s)");
    // Ist der Spieler weit vorbei, bekommt es einen neuen Platz oder wird geparkt.
    racer.route_distance += 600.0f;
    racer.velocity = {30, 0, 0};
    for (int s = 0; s < 60; ++s) t->step(dt, {racer}, true);
    check(t->car(0).state != TrafficState::Hit, "weit zurück wird es neu gesetzt");
    t->clear_around(t->car(0).vehicle->position(), 5.0f);
    check(t->car(0).state == TrafficState::Parked && !t->visible(0), "clear_around parkt Autos an der Stelle");
}

NFSU_TEST_DATA(traffic_waits_before_start) {
    const Env env(game_dir, 1001);
    const std::unique_ptr<Traffic> t = env.make(1);
    const std::vector<TrafficRacer> racers = env.grid();
    const Vec3 before = t->car(0).vehicle->position();
    for (int s = 0; s < 300; ++s) t->step(1.0f / 60.0f, racers, false);
    const Vec3 after = t->car(0).vehicle->position();
    check(std::hypot(after.x - before.x, after.y - before.y) < 0.01f, "vor dem Start steht der Verkehr");
    // Vor dem ersten Nachsetzen (0,3 s), danach kann ein stehender Spieler Autos voraus wieder wegnehmen.
    for (int s = 0; s < 15; ++s) t->step(1.0f / 60.0f, racers, true);
    const Vec3 moved = t->car(0).vehicle->position();
    check(std::hypot(moved.x - after.x, moved.y - after.y) > 2.0f, "nach dem Start fährt er");
}
