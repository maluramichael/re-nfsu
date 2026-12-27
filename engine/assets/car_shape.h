#pragma once
// Collision shape of a car: container 0x80034020 of its GEOMETRY.BIN with a header 0x39200 (key +0x18, name +0x1c),
// vertices 0x39201 (0x30 bytes each: neighbour count u16 +8, first neighbour u16 +0xa, position +0x10) and the
// neighbour lists 0x39202. Loader of the game: Speed.exe 1.4, 0x472b00; a car takes "<NAME>_CV" (0x57f0d0).
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

struct CarShape {
    std::vector<Vec3> points;  // model coordinates of the car
    std::vector<std::vector<uint16_t>> neighbours;
};

// The first shape with the name "<car>_CV"; empty if the file has none.
CarShape load_car_shape(const ChunkFile& geometry, const std::string& car);

}  // namespace nfsu
