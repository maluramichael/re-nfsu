#include "assets/texture_material.h"

namespace nfsu {

std::vector<TextureMaterial> load_texture_materials(const ChunkFile& file) {
    constexpr uint32_t kTextureRecords = 0x33310004;  // Caliko06 docs/re/assets.md, tools/re/tpk.py
    constexpr size_t kRecordSize = 0x7c;
    std::vector<TextureMaterial> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != kTextureRecords) return;
        for (size_t k = 0; k + kRecordSize <= c.payload.size; k += kRecordSize) {
            const ByteView r = c.payload.sub(k, kRecordSize);
            TextureMaterial m;
            m.hash = r.read<uint32_t>(0x24);
            m.alpha_test = r.read<uint8_t>(0x55) == 1;
            const uint8_t blend = r.read<uint8_t>(0x56);
            m.blend = blend == 0 ? TextureBlend::None : blend == 2 ? TextureBlend::Additive : TextureBlend::Alpha;
            m.scroll = r.read<uint8_t>(0x52);
            out.push_back(m);
        }
    });
    return out;
}

}  // namespace nfsu
