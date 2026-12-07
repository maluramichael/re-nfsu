#include "assets/style_rewards.h"

namespace nfsu {
namespace {
constexpr uint32_t kStyleRewards = 0x00034a08;
constexpr size_t kRowSize = 0x20;
}  // namespace

std::vector<StyleReward> load_style_rewards(const ChunkFile& globalb) {
    std::vector<StyleReward> out;
    for (const Chunk& c : globalb.top_level()) {
        if (c.id != kStyleRewards) continue;
        const ByteView p = c.payload;
        // Vor der ersten Zeile liegen Füllbytes zur Ausrichtung.
        for (size_t o = p.size % kRowSize; o + kRowSize <= p.size; o += kRowSize)
            out.push_back({p.read<int32_t>(o), StyleRewardKind(p.read<uint16_t>(o + 4)), p.read<uint32_t>(o + 8),
                           p.read<uint32_t>(o + 0x1c)});
    }
    return out;
}

}  // namespace nfsu
