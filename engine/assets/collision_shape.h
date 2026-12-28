#pragma once
// Collision shapes: container 0x80034020 (GEOMETRY.BIN of a car, TRACKB of a track) with a header 0x39200 (key +0x18,
// name +0x1c), vertices 0x39201 (0x30 bytes each: neighbour count u16 +8, first neighbour u16 +0xa, position +0x10) and
// the neighbour lists 0x39202. Loader of the game: Speed.exe 1.4, 0x472b00, search by key 0x472c60.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

struct CollisionShape {
    uint32_t key = 0;
    std::string name;
    std::vector<Vec3> points;  // model coordinates
    std::vector<std::vector<uint16_t>> neighbours;
};

[[nodiscard]] std::vector<CollisionShape> load_collision_shapes(const ChunkFile& file);

}  // namespace nfsu
