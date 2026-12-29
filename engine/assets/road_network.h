#pragma once
// Straßennetz einer Strecke (TRACKB<id>.lzc): Sektionen mit Knoten und Spuren (Chunk 0x34121), Abzweige (0x34122),
// Kreuzungen (0x34123) und Spawnpunkte des Verkehrs (0x34124). Nur Leser, die Regeln liegen in game/traffic.
// Format: Caliko06 docs/re/traffic.md "Chunks", "Section", "Node", am eigenen Speicherabbild und an den Dateien
// nachgeprüft; Einzelnachweise je Feld in docs/module-traffic.md.
#include <array>
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Verkehrsspuren: 11..16 fahren in Knotenreihenfolge (Seite 0), 17..22 entgegen (Seite 1). Hier als Seite 0/1 und
// Spur 0..5 von der Straßenmitte nach außen.
constexpr int kTrafficLanes = 6;
// Racing lines per direction, line 0 the fastest (the performance class picks one, 0x432e80). Slots 0 to 4 forward,
// 5 to 9 in reverse.
constexpr int kRacingLines = 5;

struct RoadNode {
    Vec3 position;             // +0
    Vec3 forward;              // +0xc/+0x10: Richtung zum nächsten Knoten
    Vec3 backward;             // +0x14/+0x18: Richtung zum vorigen Knoten
    float width_left = 0;      // +0x24: road edge left of the node in node order, m (0x5aab20)
    float width_right = 0;     // +0x28: road edge right of it
    float cross_slope = 0;     // +0x2c: rise per metre to the right in node order (0x4422b0)
    float slope[2] = {};       // +0x30/+0x34: rise per metre to the next / to the previous node (0x4550c0, 0x4551d0)
    float route_distance = 0;  // +0x38: Strecke auf der Rennroute in Knotenrichtung der Route (0x442570)
    std::array<float, 2 * kTrafficLanes> lane_offset{};   // +0x52: s16 in 1/256 m, entlang (ty, -tx) der Seite
    std::array<uint8_t, 2 * kTrafficLanes> lane_speed{};  // +0x75: Tempo der Spur in m/s (0x42adf0)
    std::array<float, 2 * kRacingLines> line_offset{};    // +0x3c: s16 in 1/256 m, along (ty, -tx) of travel()
    std::array<uint8_t, 2 * kRacingLines> line_speed{};   // +0x6a: speed of the line in m/s
    uint8_t link[2] = {0xff, 0xff};                       // +0x81/+0x82: Index in RoadNetwork::links, 0xff = keiner
    uint32_t flags = 0;                                   // +0x84

    // Bit 25 bzw. 26: Verkehr darf hier in dieser Richtung stehen (0x4420b0).
    bool traffic_allowed(int side) const { return (flags & (side ? 0x04000000u : 0x02000000u)) != 0; }
    int junction() const { return int((flags >> 20) & 31u); }  // Bits 20..24 (0x44d570), 31 = keine
    // Richtung, in die auf dieser Seite gefahren wird (0x456e90).
    Vec3 travel(int side) const { return side ? backward : forward; }
    // Spurmitte: Knoten + (ty, -tx) * Versatz (0x456e90).
    Vec3 lane_point(int side, int lane) const { return beside(side, lane_offset[size_t(side * kTrafficLanes + lane)]); }
    // Point of a racing line next to the node (0x5a7a10, 0x442330).
    Vec3 line_point(int side, int line) const { return beside(side, line_offset[size_t(side * kRacingLines + line)]); }
    float speed(int side, int lane) const { return float(lane_speed[size_t(side * kTrafficLanes + lane)]); }

private:
    // offset: metres to the right of the direction of travel.
    Vec3 beside(int side, float offset) const {
        const Vec3 t = travel(side);
        return {position.x + t.y * offset, position.y - t.x * offset, position.z};
    }
};

struct RoadSection {
    int id = 0;                                        // +0xa, 0..127 (Spawnpunkt-Sektionen ab 100)
    int list = 0;                                      // +0xc: 1 = Seitenstraße eines Spawnpunkts
    std::array<bool, 2 * kTrafficLanes> lanes{};       // +0x270..+0x27b
    std::array<bool, 2 * kRacingLines> racing_line{};  // +0x34 + slot * 0x34, one of the first two bytes set
    std::vector<RoadNode> nodes;

    bool has_lane(int side, int lane) const {
        return lane >= 0 && lane < kTrafficLanes && lanes[size_t(side * kTrafficLanes + lane)];
    }
    bool has_side(int side) const {
        for (int l = 0; l < kTrafficLanes; ++l)
            if (has_lane(side, l)) return true;
        return false;
    }
};

// Abzweig (32 Byte).
struct RoadLink {
    uint16_t to_node = 0;      // +4
    uint16_t from_node = 0;    // +6
    uint8_t to_section = 0;    // +9 (Sektions-id)
    uint8_t from_section = 0;  // +0xa
    uint8_t racer_kind = 0;    // +0xb, 3 = Sackgasse
    uint8_t traffic_rule = 0;  // +0xc: 2 folgen, 4 zur Hälfte folgen, sonst ignorieren (0x583bb0)
    uint8_t side = 0;          // +0xd: gilt in dieser Fahrtrichtung (0x458bd0)
    // +0xf closes the branch (0x4628b2). 0 in every file, so it is not read.
};

// Spawnpunkt (0x108 Byte). Die Felder "[Stufe * 2 + Richtung]" haben acht Werte.
struct TrafficSpawnPoint {
    int section = 0;                      // +0 Sektions-id
    int16_t node[2] = {-1, -1};           // +4: Startknoten je Seite, -1 = keiner
    float along[2] = {};                  // +8: Verschiebung entlang der Knotenrichtung in m (0x4422b0)
    std::array<float, 8> window_begin{};  // +0x10: mal Spielertempo, mindestens 20 m (0x599fc0)
    std::array<float, 8> gap_min{};       // +0x70: Mindestabstand zu Autos der Sektion
    std::array<float, 8> gap_max{};       // +0x90
    std::array<float, 8> speed_mph{};     // +0xb0
    std::array<uint8_t, 16> allowed{};    // +0xd0 + Richtung + 4 * Stufe + 2 * Seite
    std::array<float, 8> window_end{};    // +0xe0: mal Spielertempo, mindestens 120 m
    uint8_t kind = 0;                     // +0x100: muss unter 6 liegen

    bool usable(int level, int direction, int side) const {
        return kind < 6 && node[side] >= 0 && allowed[size_t(direction + 4 * level + 2 * side)] != 0;
    }
};

// Kreuzung (0x170 Byte): die zwei Knoten, die sich die Vorfahrt teilen. Der Rest sind Laufzeitfelder.
struct RoadJunction {
    int type = 0;             // +0: 1 = the first road has the right of way (0x5aaca0), the only one in the files
    uint8_t section[2] = {};  // +4/+5
    uint16_t node[2] = {};    // +8/+0xa
};

struct RoadNetwork {
    std::vector<RoadSection> sections;
    std::vector<RoadLink> links;
    std::vector<TrafficSpawnPoint> spawn_points;
    std::vector<RoadJunction> junctions;
    std::array<int, 128> section_index{};  // Sektions-id -> Index in sections, -1 = keine

    RoadNetwork() { section_index.fill(-1); }
    const RoadSection* section(int id) const {
        if (id < 0 || id >= int(section_index.size()) || section_index[size_t(id)] < 0) return nullptr;
        return &sections[size_t(section_index[size_t(id)])];
    }
};

// Liest die vier Chunks. Ohne Straßennetz (TRACKB1099) bleibt alles leer; passen Größen oder Verweise nicht
// zusammen, wirft die Funktion.
RoadNetwork load_road_network(const ChunkFile& trackb);

}  // namespace nfsu
