#include "assets/solid_markers.h"

#include "assets/chunk_ids.h"

namespace nfsu {
namespace {
constexpr uint32_t kSolidMarkers = 0x0013401a;
constexpr size_t kMarkerSize = 0x50;
}  // namespace

std::unordered_map<uint32_t, std::vector<SolidMarker>> load_solid_markers(const ChunkFile& file) {
    std::unordered_map<uint32_t, std::vector<SolidMarker>> out;
    file.walk([&](const Chunk& solid, int) {
        if (solid.id != chunk_id::Solid) return;
        uint32_t hash = 0;
        std::vector<SolidMarker> markers;
        for (const Chunk& c : file.children(solid.payload)) {
            if (c.id == chunk_id::SolidHeader) {
                hash = c.aligned_payload(file.bytes(), 0x10).read<uint32_t>(0x10);
            } else if (c.id == kSolidMarkers) {
                const size_t count = c.payload.size / kMarkerSize;
                const size_t start = c.payload.size - count * kMarkerSize;
                for (size_t i = 0; i < count; ++i) {
                    const ByteView r = c.payload.sub(start + i * kMarkerSize, kMarkerSize);
                    SolidMarker m;
                    m.hash = r.read<uint32_t>(0);
                    for (int row = 0; row < 4; ++row)
                        for (int col = 0; col < 4; ++col)
                            m.matrix.m[row][col] = r.read<float>(0x10 + 16 * row + 4 * col);
                    markers.push_back(m);
                }
            }
        }
        if (hash != 0 && !markers.empty()) out[hash] = std::move(markers);
    });
    return out;
}

}  // namespace nfsu
