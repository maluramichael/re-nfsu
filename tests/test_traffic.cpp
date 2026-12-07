// Verkehr (docs/module-traffic.md): Leser des Straßennetzes und der Verkehrsdaten.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/car_parts.h"
#include "assets/chunk.h"
#include "assets/road_network.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "game/route.h"
#include "game/traffic.h"
#include "scene/traffic_models.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

ChunkFile globalb_of(const std::string& game_dir) {
    return ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN"));
}

std::string n(size_t v) {
    return std::to_string(v);
}

}  // namespace

NFSU_TEST_DATA(traffic_road_networks_all_tracks) {
    const std::vector<TrackInfo> tracks = load_track_infos(globalb_of(game_dir));
    // Sektionen / Knoten / Abzweige / Kreuzungen / Spawnpunkte, aus den Dateien gezählt.
    struct Expected {
        int id;
        size_t sections, nodes, links, junctions, spawns;
    };
    const Expected expected[] = {{1001, 25, 1361, 66, 0, 4},
                                 {1006, 17, 931, 42, 5, 6},
                                 {1107, 43, 3216, 144, 7, 6},
                                 {1202, 13, 785, 36, 0, 0},
                                 {1214, 12, 577, 26, 0, 6}};
    size_t spawns = 0, junctions = 0, junctions_in_two = 0, loaded = 0, lane_nodes = 0, stopped = 0;
    int spawn_list_bad = 0, junction_bad = 0, matched = 0;
    for (const TrackInfo& t : tracks) {
        const RoadNetwork net = load_road_network(ChunkFile::load(path_join(game_dir, t.trackb_path())));
        ++loaded;
        size_t nodes = 0;
        std::vector<int> used(net.junctions.size(), 0);
        for (const RoadSection& s : net.sections) {
            nodes += s.nodes.size();
            for (const RoadNode& node : s.nodes) {
                const int j = node.junction();
                if (j != 31) {
                    if (size_t(j) < used.size())
                        ++used[size_t(j)];
                    else
                        ++junction_bad;
                }
                for (int side = 0; side < 2; ++side)
                    for (int lane = 0; lane < kTrafficLanes; ++lane)
                        if (s.has_lane(side, lane)) {
                            ++lane_nodes;
                            stopped += node.speed(side, lane) <= 0;
                        }
            }
        }
        for (int u : used) junctions_in_two += u == 2;
        for (const TrafficSpawnPoint& p : net.spawn_points) spawn_list_bad += net.section(p.section)->list != 1;
        spawns += net.spawn_points.size();
        junctions += net.junctions.size();
        for (const Expected& e : expected) {
            if (e.id != t.id) continue;
            ++matched;
            check(net.sections.size() == e.sections && nodes == e.nodes && net.links.size() == e.links &&
                      net.junctions.size() == e.junctions && net.spawn_points.size() == e.spawns,
                  "Straßennetz " + std::to_string(t.id) + ": " + n(net.sections.size()) + " Sektionen, " + n(nodes) +
                      " Knoten, " + n(net.links.size()) + " Abzweige, " + n(net.junctions.size()) + " Kreuzungen, " +
                      n(net.spawn_points.size()) + " Spawnpunkte");
        }
        if (t.id == 1099) check(net.sections.empty(), "1099 hat kein Straßennetz");
    }
    check(loaded == 31 && matched == 5, "alle 31 TRACKB gelesen (" + n(loaded) + ")");
    check(spawns == 94 && spawn_list_bad == 0,
          n(spawns) + " Spawnpunkte, alle in Sektionen der Liste 1 (falsch: " + std::to_string(spawn_list_bad) + ")");
    check(junctions == 49 && junction_bad == 0 && junctions_in_two == junctions,
          n(junctions) + " Kreuzungen, je von zwei Knoten benutzt (" + n(junctions_in_two) + ")");
    std::printf("     Spurknoten %u, davon mit Tempo 0: %u\n", unsigned(lane_nodes), unsigned(stopped));
    check(stopped * 100 < lane_nodes, "Tempo 0 nur vereinzelt");
}

NFSU_TEST_DATA(traffic_models_assemble) {
    // Jedes Verkehrsauto in jedem Lack: Teile, Haut <AUTO>_SKINn und Schatten sind da.
    const CarCatalog catalog(game_dir);
    const std::vector<TrafficKind> kinds = traffic_kinds(catalog.cars(), 1001);
    size_t built = 0, wanted = 0;
    std::string bad;
    for (const TrafficKind& kind : kinds)
        for (const uint8_t paint : kind.paints) {
            ++wanted;
            CarOptions options;
            options.traffic_skin = paint;
            const CarAssembly a = assemble_car(catalog, kind.car, options);
            const uint32_t skin = string_hash(kind.car + "_SKIN" + std::to_string(paint));
            bool used = false;
            for (const CarPiece& piece : a.pieces)
                for (const SurfaceLook& look : piece.looks) used = used || look.texture == skin;
            if (!a.pieces.empty() && a.traffic && a.missing_textures.empty() && used && catalog.has_texture(skin))
                ++built;
            else
                bad += " " + kind.car + "/" + std::to_string(paint);
        }
    check(kinds.size() == 6 && wanted > 20 && built == wanted,
          n(built) + " von " + n(wanted) + " Verkehrsmodellen mit eigener Haut" + bad);
    check(TrafficModels::visible({0, 100, 0}, {0, 0, 0}, {0, 1, 0}) &&
              !TrafficModels::visible({0, -100, 0}, {0, 0, 0}, {0, 1, 0}) &&
              !TrafficModels::visible({0, 400, 0}, {0, 0, 0}, {0, 1, 0}),
          "gezeichnet wird in Reichweite vor der Kamera");
}

NFSU_TEST_DATA(traffic_road_matches_route) {
    // Die Strecke +0x38 der Knoten ist das Maß der Rennroute: Knoten auf der Route liegen dort, wo die Projektion
    // sie auch sieht.
    for (const int id : {1001, 1102}) {
        const ChunkFile trackb = ChunkFile::load(path_join(game_dir, "Tracks/TRACKB" + std::to_string(id) + ".lzc"));
        const TrackData data = load_track_data(trackb);
        const Route route(data, false);
        const RoadNetwork net = load_road_network(trackb);
        int close = 0, good = 0;
        for (const RoadSection& s : net.sections)
            for (const RoadNode& node : s.nodes) {
                const RouteSample p = route.project(node.position);
                if (p.off_route > 8.0f) continue;
                ++close;
                good += std::fabs(route.wrap_distance(node.route_distance, p.distance)) < 25.0f;
            }
        check(close > 100 && good * 10 > close * 9, std::to_string(id) + ": " + std::to_string(good) + " von " +
                                                        std::to_string(close) + " Knoten an der Route passen");
    }
}

NFSU_TEST_DATA(traffic_data_counts_cars_and_levels) {
    const ChunkFile globalb = globalb_of(game_dir);
    const std::vector<TrackInfo> tracks = load_track_infos(globalb);
    const TrackInfo* t1202 = find_track(tracks, 1202);
    check(t1202 && t1202->traffic_count[6] == 22 && t1202->traffic_count[2] == 14, "1202: 14 bis 22 Verkehrsautos");
    check(t1202 && t1202->traffic_start_gap[1] == 775.0f && t1202->traffic_spacing[1] == 55.0f &&
              t1202->traffic_no_start_gap[0],
          "1202: Sperrzone und Abstand der Aufstellung");
    const TrackInfo* t1001 = find_track(tracks, 1001);
    // Die Plätze der Stufe 0 sind auch belegt, gelesen werden sie nie (0x4b3ac0 bricht bei Stufe 0 vorher ab).
    check(t1001 && t1001->traffic_count[2] == 12 && t1001->traffic_start_gap[0] == 500 &&
              t1001->traffic_spacing[0] == 31 && !t1001->traffic_no_start_gap[0],
          "1001: Stufe 1 mit 12 Autos, Sperrzone 500 m, Abstand 31 m");

    std::string driving;
    for (const CarTypeInfo& c : load_car_types(globalb))
        if (c.is_traffic() && c.traffic_weight[0] > 0 && !c.traffic_paints.empty()) driving += c.name + " ";
    check(driving == "4DR_SEDAN02 TAXI02 PANELVAN PARCELVAN PICKUP SUV ", "Bezirk 0 wählt sechs Modelle: " + driving);

    const std::vector<CareerEvent> events =
        load_career_events(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    int per_level[4] = {};
    int drift = 0, drift_with_traffic = 0;
    for (const CareerEvent& e : events) {
        if (e.traffic_level < 4) ++per_level[e.traffic_level];
        if (e.mode == 3) ++drift, drift_with_traffic += e.traffic_level != 0;
    }
    check(per_level[0] == 38 && per_level[1] == 32 && per_level[2] == 36 && per_level[3] == 10,
          "Events je Verkehrsstufe " + std::to_string(per_level[0]) + "/" + std::to_string(per_level[1]) + "/" +
              std::to_string(per_level[2]) + "/" + std::to_string(per_level[3]));
    check(drift == 19 && drift_with_traffic == 0, "alle 19 Drift-Events ohne Verkehr");

    const TrackData data = load_track_data(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")));
    float lo = 0, hi = 0;
    bool found = false;
    for (const TrackZone& z : data.zones)
        if (!found && z.traffic_spacing(1, lo, hi)) found = lo == 80 && hi == 95;
    check(found, "1001: Dichtezone Stufe 1 = 80 bis 95 m");
}
