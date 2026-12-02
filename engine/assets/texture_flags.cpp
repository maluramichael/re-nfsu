#include "assets/texture_flags.h"

#include "assets/chunk_ids.h"

namespace nfsu {

std::unordered_map<uint32_t, TextureAlpha> load_texture_alpha(const ChunkFile& file) {
    constexpr size_t kRecordSize = 0x7c;  // wie assets/texture_pack.cpp
    std::unordered_map<uint32_t, TextureAlpha> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != chunk_id::TextureRecords) return;
        for (size_t k = 0; k + kRecordSize <= c.payload.size; k += kRecordSize) {
            const ByteView r = c.payload.sub(k, kRecordSize);
            TextureAlpha a;
            a.usage = r.read<uint8_t>(0x55);
            a.blend = r.read<uint8_t>(0x56);
            out[r.read<uint32_t>(0x24)] = a;
        }
    });
    return out;
}

}  // namespace nfsu
