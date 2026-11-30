#include "assets/texture_material.h"

#include <stdexcept>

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
            m.scroll_step = r.read<int16_t>(0x58);
            m.scroll_speed_u = r.read<int16_t>(0x5a);
            m.scroll_speed_v = r.read<int16_t>(0x5c);
            m.scroll_static_u = r.read<int16_t>(0x5e);
            m.scroll_static_v = r.read<int16_t>(0x60);
            out.push_back(m);
        }
    });
    return out;
}

std::vector<TextureAnimation> load_texture_animations(const ChunkFile& file) {
    constexpr uint32_t kPack = 0xb0300100, kHeader = 0x30300101, kSets = 0x30300102, kFrames = 0x30300103;
    constexpr size_t kSetSize = 0x34, kFrameSize = 0x10;
    std::vector<TextureAnimation> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != kPack) return;
        ByteView sets, frames;
        for (const Chunk& part : file.children(c.payload)) {
            if (part.id == kHeader && part.payload.size >= 4 && part.payload.read<uint32_t>(0) != 1)
                throw std::runtime_error(file.name() + ": Texturanimation mit Version != 1");  // 0x545c60 prüft 1
            if (part.id == kSets) sets = part.payload;
            if (part.id == kFrames) frames = part.payload;
        }
        size_t frame = 0;
        for (size_t k = 0; k + kSetSize <= sets.size; k += kSetSize) {
            const ByteView s = sets.sub(k, kSetSize);
            TextureAnimation a;
            a.name = s.read_string(0, 0x18);
            a.hash = s.read<uint32_t>(0x18);
            const int count = s.read<int32_t>(0x1c);
            a.frames_per_second = s.read<int32_t>(0x20);
            a.clock = s.read<int32_t>(0x24);
            // TexAnim::ResolveFrames 0x545d50: die Bilder aller Sätze liegen hintereinander.
            for (int i = 0; i < count; ++i, ++frame) {
                if ((frame + 1) * kFrameSize > frames.size)
                    throw std::runtime_error(file.name() + ": Texturanimation " + a.name + " hat zu wenige Bilder");
                a.frames.push_back(frames.read<uint32_t>(frame * kFrameSize));
            }
            out.push_back(std::move(a));
        }
    });
    return out;
}

}  // namespace nfsu
