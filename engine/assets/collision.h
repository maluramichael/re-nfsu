#pragma once
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Streckenkollision aus TRACKB<id>.lzc, fünf Chunks auf oberster Ebene (Lader Speed.exe 0x441380):
//   0x34130 Quadtree (wmap), 0x34131 Zellen (wcell), 0x34132 Polygone (wsrc),
//   0x34133 Polygonindex (widx), 0x34134 Weltgrenzen.
// Quelle: Caliko06 docs/re/track.md Abschnitte "Structures" und "Flow" Punkt 5, docs/re/assets.md Tabelle
// "Chunk ids", Dekompilat 0x441380, 0x441530, 0x441660, 0x43fd20, 0x43ff30.

// Zeilenbyte +3 eines Polygons (landet im Spiel in Körper +0xa).
namespace collision_flag {
constexpr uint8_t Flag1 = 0x01;    // Bedeutung offen; 0x440a40 nimmt solche Flächen nicht als schnellen Treffer
constexpr uint8_t Wall = 0x02;     // 0x4407b0: erste Nicht-Boden-Gruppe; in allen TRACKB senkrecht (Test)
constexpr uint8_t ZTimes4 = 0x04;  // z der Vertices mal 4.0 (0x43ff30, Konstante 0x6cc908 = 4.0)
constexpr uint8_t Flag8 = 0x08;    // 0x4407b0: zweite Nicht-Boden-Gruppe; Normalen meist nach unten (Decken), Befund
constexpr uint8_t Quad = 0x10;     // vier Ecken (Körpertyp 4), sonst Dreieck (Typ 3), 0x43ff30
constexpr uint8_t NotGround = Wall | Flag8;  // (flags & 0x0a) == 0 heißt Boden (0x4407b0)
}  // namespace collision_flag

// Ein dekodiertes Polygon aus wsrc (0x34132, Zeile 0x20 Byte).
struct CollisionPolygon {
    Vec3 v[4];                         // Ecken; beim Dreieck ist v[3] ungenutzt für die Fläche, siehe vertex_count
    uint8_t vertex_count;              // 4 mit Flag Quad, sonst 3
    uint8_t flags;                     // Zeilenbyte +3, Bits siehe collision_flag
    uint8_t surface;                   // Zeilenbyte +2 (Körper +0xb), 0x440a40 gibt es als Oberflächenart zurück
    float min_x, min_y, max_x, max_y;  // Rechteck in xy aus dem Auswahlbyte +1
    Vec3 normal;                       // normiert, (v1 - v0) x (v2 - v0) wie 0x43ff30
    float plane_d;                     // dot(normal, v0)

    bool is_ground() const { return (flags & collision_flag::NotGround) == 0; }
    bool contains_xy(float x, float y) const { return x >= min_x && x <= max_x && y >= min_y && y <= max_y; }
};

// Zelle des 32-m-Rasters (0x34131, 16 Byte): f32 x, f32 y, u32 erster widx-Eintrag, u32 Anzahl.
// x, y ist die Zellmitte (Befund in allen 31 TRACKB: x - 16 und y - 16 sind Vielfache von 32, Test
// collision_polygons_all). Die widx-Liste enthält jedes Polygon, dessen Fläche die Zelle schneidet, nicht nur
// das Rechteck (ebenda). Das Spiel liest x, y in 0x441530/0x441660 nicht.
struct CollisionCell {
    float x = 0, y = 0;
    uint32_t first = 0;
    uint32_t count = 0;
};

class CollisionData {
public:
    // Liest die Chunks 0x34130..0x34134 einer TRACKB-Datei. Wirft std::runtime_error, wenn ein Teil fehlt
    // oder ein Index aus dem Bereich zeigt.
    static CollisionData load(const ChunkFile& trackb);

    // Kantenlänge einer Rasterzelle und Ursprung des Quadtrees (0x441530: Abstieg ab -16384.0 über 10 Stufen,
    // halbe Breite (1 << stufe) * 32.0 * 0.5, Konstanten 0x6cc8f4 = 32.0 und 0x6cc7dc = 0.5).
    static constexpr float kCellSize = 32.0f;
    static constexpr float kTreeOrigin = -16384.0f;
    static constexpr int kTreeLevels = 10;

    const std::vector<CollisionPolygon>& polygons() const { return polygons_; }
    const std::vector<CollisionCell>& cells() const { return cells_; }
    const std::vector<uint16_t>& index() const { return index_; }
    size_t node_count() const { return nodes_.size() / 4; }
    Vec3 bounds_min() const { return bounds_min_; }
    Vec3 bounds_max() const { return bounds_max_; }

    // Zelle unter (x, y) über den Quadtree, nullptr wenn dort keine liegt (0x441530 ohne Rückfall).
    const CollisionCell* find_cell(float x, float y) const;

    // Indizes aller Polygone, deren xy-Rechteck das Rechteck [min, max] berührt, ohne Doppelte.
    // Läuft wie 0x441c10 über alle 32-m-Zellen des Rechtecks (0x441660 prüft je Zelle das Rechteck).
    void collect(float min_x, float min_y, float max_x, float max_y, std::vector<uint32_t>& out) const;

private:
    std::vector<uint16_t> nodes_;  // wmap, 4 Kinder je Knoten (8 Byte), Knoten 0 ist die Wurzel
    std::vector<CollisionCell> cells_;
    std::vector<CollisionPolygon> polygons_;
    std::vector<uint16_t> index_;
    Vec3 bounds_min_, bounds_max_;
};

// Dekodiert eine einzelne wsrc-Zeile (32 Byte). Für Tests und Werkzeuge öffentlich.
CollisionPolygon decode_collision_polygon(ByteView row);

}  // namespace nfsu
