#include "assets/plane.h"

#include <algorithm>

#include "core/hash.h"

namespace nfsu {

std::optional<MovingObjectRecord> find_plane(const ChunkFile& trackb) {
    static constexpr uint32_t kKind = string_hash("WorldObject"), kName = string_hash("XO_PlaneA_1b_01");
    const std::vector<MovingObjectRecord> records = read_moving_objects(trackb);
    const auto plane = std::find_if(records.begin(), records.end(),
                                    [](const MovingObjectRecord& r) { return r.kind == kKind && r.name == kName; });
    return plane == records.end() ? std::nullopt : std::optional(*plane);
}

PlaneData load_plane(const ChunkFile& trackb, const MovingObjectRecord& plane, const ChunkFile& ingameb) {
    return {plane.model, load_object_way(ingameb, plane), read_object_triggers(trackb, ObjectTrigger::Kind::Plane)};
}

}  // namespace nfsu
