#pragma once
// Collision of a track made up of a few faces, for tests that need ground and walls but no game data. It writes the
// five chunks of a TRACKB file (engine/assets/collision.h) and reads them with the loader of the game files.
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "assets/chunk.h"
#include "assets/collision.h"
#include "physics/track_collision.h"

namespace nfsu::test {

// Four corners, the front is where they run anticlockwise. They lie on the grid of the file: x and y in steps of 1/8 m,
// z from 0 to 127 m.
struct BuiltFace {
    std::array<Vec3, 4> corners;
    uint8_t flags = 0;  // collision_flag
};

class BuiltTrack {
public:
    // The faces are found in the cells of 32 m that touch the rectangle from `from` to `to`.
    BuiltTrack(const std::vector<BuiltFace>& faces, Vec3 from, Vec3 to) {
        for (unsigned row = cell_at(from.y); row <= cell_at(to.y); ++row)
            for (unsigned column = cell_at(from.x); column <= cell_at(to.x); ++column)
                add_cell(column, row, static_cast<uint32_t>(faces.size()));
        chunk(0x34130, nodes_);
        chunk(0x34131, cells_);
        std::vector<Polygon> polygons;
        std::vector<uint16_t> index;
        for (const BuiltFace& f : faces) {
            index.push_back(static_cast<uint16_t>(polygons.size()));
            polygons.push_back(polygon(f));
        }
        chunk(0x34132, polygons);
        chunk(0x34133, index);
        chunk(0x34134, std::vector<float>{from.x, from.y, from.z, 0, to.x, to.y, to.z, 0});
    }

    TrackCollision collision() const { return TrackCollision::load(ChunkFile::from_bytes(bytes_, "built track")); }

private:
    using Node = std::array<uint16_t, 4>;
    struct Polygon {
        uint8_t mark, select, surface, flags;
        int16_t z_high, slot;
        std::array<int16_t, 4> x, y, z_low;
    };
    static_assert(sizeof(Polygon) == 0x20);

    // Every cell lists all faces, the query sorts out by their rectangles.
    void add_cell(unsigned column, unsigned row, uint32_t faces) {
        size_t node = 0;
        for (int bit = CollisionData::kTreeLevels - 1; bit > 0; --bit) {
            const size_t child = child_of(column, row, bit);
            if (nodes_[node][child] == 0) {
                nodes_[node][child] = static_cast<uint16_t>(nodes_.size());
                nodes_.push_back({});
            }
            node = nodes_[node][child];
        }
        nodes_[node][child_of(column, row, 0)] = static_cast<uint16_t>(cells_.size());
        cells_.push_back({cell_middle(column), cell_middle(row), 0, faces});
    }

    static unsigned cell_at(float place) {
        return static_cast<unsigned>((place - CollisionData::kTreeOrigin) / CollisionData::kCellSize);
    }
    static float cell_middle(unsigned cell) {
        return CollisionData::kTreeOrigin + (static_cast<float>(cell) + 0.5f) * CollisionData::kCellSize;
    }

    static size_t child_of(unsigned column, unsigned row, int bit) {
        return (column >> bit & 1u) | (row >> bit & 1u) << 1;
    }

    static Polygon polygon(const BuiltFace& face) {
        Polygon p{};
        p.flags = static_cast<uint8_t>(face.flags | collision_flag::Quad);
        unsigned min_x = 0, min_y = 0, max_x = 0, max_y = 0;
        for (unsigned i = 0; i < 4; ++i) {
            const Vec3 v = face.corners[i];
            p.x[i] = static_cast<int16_t>(v.x * 8);
            p.y[i] = static_cast<int16_t>(v.y * 8);
            p.z_low[i] = static_cast<int16_t>(v.z * 256);
            if (p.x[i] < p.x[min_x]) min_x = i;
            if (p.y[i] < p.y[min_y]) min_y = i;
            if (p.x[i] > p.x[max_x]) max_x = i;
            if (p.y[i] > p.y[max_y]) max_y = i;
        }
        p.select = static_cast<uint8_t>(min_x | min_y << 2 | max_x << 4 | max_y << 6);
        return p;
    }

    // The payload starts at a multiple of 16 in the file, a chunk of id 0 fills the gap.
    template <class Row>
    void chunk(uint32_t id, const std::vector<Row>& rows) {
        const size_t gap = (24 - bytes_.size() % 16) % 16;
        if (gap != 0) {
            const size_t fill = gap < 8 ? gap + 8 : gap - 8;
            header(0, fill);
            bytes_.resize(bytes_.size() + fill);
        }
        const size_t size = rows.size() * sizeof(Row);
        header(id, size);
        const size_t at = bytes_.size();
        bytes_.resize(at + size);
        std::memcpy(bytes_.data() + at, rows.data(), size);
    }

    void header(uint32_t id, size_t size) {
        const uint32_t words[2] = {id, static_cast<uint32_t>(size)};
        const size_t at = bytes_.size();
        bytes_.resize(at + sizeof words);
        std::memcpy(bytes_.data() + at, words, sizeof words);
    }

    std::vector<Node> nodes_{Node{}};
    std::vector<CollisionCell> cells_{CollisionCell{}};  // row 0 is a placeholder, child 0 means empty
    std::vector<uint8_t> bytes_;
};

}  // namespace nfsu::test
