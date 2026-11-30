#include "assets/track.h"

#include "assets/chunk_ids.h"

namespace nfsu {

std::vector<Vec3> load_track_path(const ChunkFile& trackb) {
    constexpr size_t kNodeSize = 0x14;
    std::vector<Vec3> nodes;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != chunk_id::TrackPathNodes) return;
        for (size_t k = 0; k + kNodeSize <= c.payload.size; k += kNodeSize)
            nodes.push_back({c.payload.read<float>(k), c.payload.read<float>(k + 4), 0.0f});
    });
    return nodes;
}

}  // namespace nfsu
