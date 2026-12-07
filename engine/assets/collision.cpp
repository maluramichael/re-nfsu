#include "assets/collision.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <string>

namespace nfsu {
namespace {

constexpr uint32_t kQuadtreeId = 0x00034130;
constexpr uint32_t kCellsId = 0x00034131;
constexpr uint32_t kPolygonsId = 0x00034132;
constexpr uint32_t kIndexId = 0x00034133;
constexpr uint32_t kBoundsId = 0x00034134;

constexpr size_t kNodeRowSize = 8;
constexpr size_t kCellRowSize = 16;
constexpr size_t kPolygonRowSize = 0x20;

// Gitterkoordinate eines Vertex: (s16 << 13) * 2^-16 = s16 / 8 (0x43fd20, Konstante 0x6cc83c = 2^-16).
float grid_xy(int16_t v) {
    return float(double(int32_t(v) * 8192) / 65536.0);
}

// Höhe eines Vertex: ((zhi * 256 + zlo) * 256) * 2^-16 = zhi + zlo / 256 (0x43fd20). Das Spiel rechnet in
// 32 Bit und wandelt dann exakt nach float; double hier liefert dieselbe Rundung.
float grid_z(int16_t hi, int16_t lo) {
    return float(double((int64_t(hi) * 256 + lo) * 256) / 65536.0);
}

std::string hex(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "0x%x", v);
    return buf;
}

}  // namespace

CollisionPolygon decode_collision_polygon(ByteView row) {
    // wsrc-Zeile 0x20 (track.md "Structures"): +0 Markierbyte (Laufzeit), +1 Auswahlbyte für das Rechteck,
    // +2 Oberflächenart, +3 Flags, +4 s16 z hoch, +6 s16 Körperslot (Laufzeit), +8 s16 x[4], +0x10 s16 y[4],
    // +0x18 s16 z niedrig[4].
    CollisionPolygon p{};
    const uint8_t select = row.read<uint8_t>(1);
    p.surface = row.read<uint8_t>(2);
    p.flags = row.read<uint8_t>(3);
    const int16_t z_hi = row.read<int16_t>(4);
    int16_t xs[4], ys[4];
    for (int i = 0; i < 4; ++i) {
        xs[i] = row.read<int16_t>(0x08 + i * 2);
        ys[i] = row.read<int16_t>(0x10 + i * 2);
        p.v[i] = {grid_xy(xs[i]), grid_xy(ys[i]), grid_z(z_hi, row.read<int16_t>(0x18 + i * 2))};
        // 0x43ff30: Flag 4 streckt z aller vier Ecken mit 4.0 (0x6cc908).
        if (p.flags & collision_flag::ZTimes4) p.v[i].z *= 4.0f;
    }
    p.vertex_count = (p.flags & collision_flag::Quad) ? 4 : 3;

    // 0x43ff30 / 0x441660: Das Auswahlbyte nennt je zwei Bit, welche Ecke min x, min y, max x, max y liefert.
    p.min_x = grid_xy(xs[select & 3]);
    p.min_y = grid_xy(ys[(select >> 2) & 3]);
    p.max_x = grid_xy(xs[(select >> 4) & 3]);
    p.max_y = grid_xy(ys[(select >> 6) & 3]);

    // 0x43ff30: Normale aus (v1 - v0) x (v2 - v0), normiert (bNormalize3), d = dot(v0, n).
    p.normal = normalize(cross(p.v[1] - p.v[0], p.v[2] - p.v[0]));
    p.plane_d = dot(p.normal, p.v[0]);
    return p;
}

CollisionData CollisionData::load(const ChunkFile& trackb) {
    const ByteView file = trackb.bytes();
    CollisionData d;
    bool have[5] = {};
    // Der Lader 0x441380 bekommt nur Chunks der obersten Ebene (Ladertabelle 0x7007e0 über 0x441ed0).
    for (const Chunk& c : trackb.top_level()) {
        switch (c.id) {
            case kQuadtreeId: {
                // Nutzdaten ab der nächsten 16-Byte-Grenze ((chunk + 0x17) & ~0xf), Zeilen 8 Byte.
                const ByteView v = c.aligned_payload(file, 16);
                d.nodes_.resize(v.size / kNodeRowSize * 4);
                for (size_t k = 0; k < d.nodes_.size(); ++k) d.nodes_[k] = v.read<uint16_t>(k * 2);
                have[0] = true;
                break;
            }
            case kCellsId: {
                // Ebenfalls 16-Byte-ausgerichtet, Zeilen 16 Byte, Zeile 0 ist ein Platzhalter.
                const ByteView v = c.aligned_payload(file, 16);
                d.cells_.resize(v.size / kCellRowSize);
                for (size_t k = 0; k < d.cells_.size(); ++k) {
                    CollisionCell& cell = d.cells_[k];
                    cell.x = v.read<float>(k * kCellRowSize);
                    cell.y = v.read<float>(k * kCellRowSize + 4);
                    cell.first = v.read<uint32_t>(k * kCellRowSize + 8);
                    cell.count = v.read<uint32_t>(k * kCellRowSize + 12);
                }
                have[1] = true;
                break;
            }
            case kPolygonsId: {
                // Ohne Ausrichtung direkt ab den Nutzdaten, Anzahl = Größe >> 5.
                const size_t n = c.payload.size / kPolygonRowSize;
                d.polygons_.reserve(n);
                for (size_t k = 0; k < n; ++k)
                    d.polygons_.push_back(
                        decode_collision_polygon(c.payload.sub(k * kPolygonRowSize, kPolygonRowSize)));
                have[2] = true;
                break;
            }
            case kIndexId: {
                // u16-Liste ohne Ausrichtung, Anzahl = Größe >> 1.
                d.index_.resize(c.payload.size / 2);
                for (size_t k = 0; k < d.index_.size(); ++k) d.index_[k] = c.payload.read<uint16_t>(k * 2);
                have[3] = true;
                break;
            }
            case kBoundsId: {
                // 16-Byte-ausgerichtet: min xyz bei +0, max xyz bei +0x10 (0x441380 kopiert 7 Dwords ohne +0xc).
                const ByteView v = c.aligned_payload(file, 16);
                d.bounds_min_ = {v.read<float>(0), v.read<float>(4), v.read<float>(8)};
                d.bounds_max_ = {v.read<float>(0x10), v.read<float>(0x14), v.read<float>(0x18)};
                have[4] = true;
                break;
            }
            default:
                break;
        }
    }
    for (int i = 0; i < 5; ++i)
        if (!have[i]) throw std::runtime_error(trackb.name() + ": Kollisionschunk " + hex(kQuadtreeId + i) + " fehlt");

    // Verweise prüfen, damit die Abfragen später ohne Bereichsprüfung laufen können.
    for (uint16_t child : d.nodes_)
        if (child >= std::max(d.nodes_.size() / 4, d.cells_.size()))
            throw std::runtime_error(trackb.name() + ": Quadtree-Kind " + std::to_string(child) + " außerhalb");
    for (const CollisionCell& cell : d.cells_)
        if (cell.first > d.index_.size() || cell.count > d.index_.size() - cell.first)
            throw std::runtime_error(trackb.name() + ": Zelle zeigt aus widx heraus");
    for (uint16_t poly : d.index_)
        if (poly >= d.polygons_.size())
            throw std::runtime_error(trackb.name() + ": widx-Eintrag " + std::to_string(poly) + " außerhalb von wsrc");
    return d;
}

const CollisionCell* CollisionData::find_cell(float x, float y) const {
    // 0x441530: Ab der Wurzel (Knoten 0) je Stufe das Kind wählen, Bit 0 = x in der oberen Hälfte,
    // Bit 1 = y in der oberen Hälfte. Kind 0 heißt leer. Auf Stufe 1 ist das Kind eine Zeile in wcell.
    if (nodes_.empty()) return nullptr;
    float lo_x = kTreeOrigin, lo_y = kTreeOrigin;
    size_t node = 0;
    for (int level = kTreeLevels; level >= 1; --level) {
        const float half = float(1 << level) * kCellSize * 0.5f;
        unsigned child = 0;
        if (x >= lo_x + half) {
            child |= 1;
            lo_x += half;
        }
        if (y >= lo_y + half) {
            child |= 2;
            lo_y += half;
        }
        if (node * 4 + child >= nodes_.size()) return nullptr;
        const uint16_t next = nodes_[node * 4 + child];
        if (next == 0) return nullptr;
        if (level == 1) return next < cells_.size() ? &cells_[next] : nullptr;
        node = next;
    }
    return nullptr;
}

void CollisionData::collect(float min_x, float min_y, float max_x, float max_y, std::vector<uint32_t>& out) const {
    out.clear();
    // 0x441c10: nur innerhalb von (-32768, 32767) (Konstanten 0x6ccce8, 0x6cc8c8).
    if (!(min_x > -32768.0f && max_x < 32767.0f && min_y > -32768.0f && max_y < 32767.0f)) return;
    const float start_x = std::floor(min_x / kCellSize) * kCellSize;  // 0x441500: & 0xffe00000 in 1/65536
    const float start_y = std::floor(min_y / kCellSize) * kCellSize;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Vielfache der Zellgröße sind in float exakt
    for (float y = start_y; y <= max_y; y += kCellSize) {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Vielfache der Zellgröße sind in float exakt
        for (float x = start_x; x <= max_x; x += kCellSize) {
            const CollisionCell* cell = find_cell(x, y);
            if (!cell) continue;
            for (uint32_t k = cell->first; k < cell->first + cell->count; ++k) {
                const uint16_t i = index_[k];
                const CollisionPolygon& p = polygons_[i];
                // 0x441660: Rechteck des Polygons gegen das Abfragerechteck, Grenzen eingeschlossen.
                if (p.min_x <= max_x && p.min_y <= max_y && p.max_x >= min_x && p.max_y >= min_y) out.push_back(i);
            }
        }
    }
    // Statt des Markierbytes +0 (0x441660) Doppelte aus Nachbarzellen nachträglich entfernen.
    std::sort(out.begin(), out.end());
    out.erase(std::unique(out.begin(), out.end()), out.end());
}

}  // namespace nfsu
