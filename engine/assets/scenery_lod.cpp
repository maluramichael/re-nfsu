#include "assets/scenery_lod.h"

#include "assets/chunk_ids.h"

namespace nfsu {

std::vector<std::vector<SlotLod>> load_scenery_lods(const ChunkFile& file) {
    constexpr size_t kSlotSize = 0x48;  // wie assets/scenery.cpp, Speed.exe 0x4457c0 (Größe / 72)
    std::vector<std::vector<SlotLod>> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != chunk_id::ScenerySection) return;
        std::vector<SlotLod> slots;
        for (const Chunk& part : file.children(c.payload)) {
            if (part.id != chunk_id::SceneryModelSlots) continue;
            for (size_t k = 0; k + kSlotSize <= part.payload.size; k += kSlotSize) {
                SlotLod lod;
                for (int i = 0; i < 6; ++i) lod.min_size[i] = part.payload.read<int16_t>(k + 0x18 + i * 2);
                slots.push_back(lod);
            }
        }
        out.push_back(std::move(slots));
    });
    return out;
}

}  // namespace nfsu
