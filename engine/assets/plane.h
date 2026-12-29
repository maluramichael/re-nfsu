#pragma once
// The plane that takes off beside track 1004: its model, its flight and the place that starts it. Speed.exe 1.4: start
// 0x4281e0. docs/module-plane.md.
#include <cstdint>
#include <optional>
#include <vector>

#include "assets/chunk.h"
#include "assets/moving_object.h"

namespace nfsu {

struct PlaneData {
    uint32_t model = 0;  // hash of the solid
    ObjectWay way;
    std::vector<ObjectTrigger> triggers;  // only 1004 has one
};

// Nothing on a track without the plane.
[[nodiscard]] std::optional<MovingObjectRecord> find_plane(const ChunkFile& trackb);
// plane: from find_plane. ingameb: Global/InGameB.lzc with the flight.
[[nodiscard]] PlaneData load_plane(const ChunkFile& trackb, const MovingObjectRecord& plane, const ChunkFile& ingameb);

}  // namespace nfsu
