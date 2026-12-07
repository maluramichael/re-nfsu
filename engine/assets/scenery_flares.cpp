#include "assets/scenery_flares.h"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace nfsu {

std::vector<LampFlareSection> load_lamp_flares(const ChunkFile& trackb) {
    constexpr uint32_t kPack = 0x80135100, kHeader = 0x135101, kRecords = 0x135102;
    constexpr size_t kRecordSize = 0x50;
    const ByteView bytes = trackb.bytes();
    std::vector<LampFlare> all;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kPack) return;
        uint32_t count = 0;
        bool have_header = false;
        for (const Chunk& part : trackb.children(c.payload)) {
            if (part.id == kHeader) {
                const ByteView h = part.aligned_payload(bytes, 0x10);  // 0x540fcc: (chunk + 0x17) & ~0xf
                if (h.read<uint32_t>(8) != 3) continue;                // 0x540fd2: Version 3
                count = h.read<uint32_t>(0x30);
                have_header = true;
            } else if (part.id == kRecords && have_header) {
                const ByteView r = part.aligned_payload(bytes, 0x10);  // 0x540fa8
                if (count * kRecordSize > r.size)
                    throw std::runtime_error(trackb.name() + ": Lampen-Flares kürzer als im Kopf angegeben");
                for (uint32_t i = 0; i < count; ++i) {
                    const ByteView x = r.sub(i * kRecordSize, kRecordSize);
                    LampFlare f;
                    f.key = x.read<uint32_t>(0x08);
                    f.enabled = x.read<uint8_t>(0x0c) != 0;
                    f.type = x.read<int8_t>(0x0d);
                    f.flags = x.read<int16_t>(0x0e);
                    f.position = {x.read<float>(0x10), x.read<float>(0x14), x.read<float>(0x18)};
                    f.direction = {x.read<float>(0x20), x.read<float>(0x24), x.read<float>(0x28)};
                    f.section = x.read<int16_t>(0x2c);
                    all.push_back(f);
                }
            }
        }
    });
    std::stable_sort(all.begin(), all.end(),
                     [](const LampFlare& a, const LampFlare& b) { return a.section < b.section; });
    std::vector<LampFlareSection> out;
    for (const LampFlare& f : all) {
        if (out.empty() || out.back().id != f.section) {
            out.push_back({});
            out.back().id = f.section;
            out.back().lo = f.position;
            out.back().hi = f.position;
        }
        LampFlareSection& s = out.back();
        s.lamps.push_back(f);
        s.lo = {std::min(s.lo.x, f.position.x), std::min(s.lo.y, f.position.y), std::min(s.lo.z, f.position.z)};
        s.hi = {std::max(s.hi.x, f.position.x), std::max(s.hi.y, f.position.y), std::max(s.hi.z, f.position.z)};
    }
    return out;
}

}  // namespace nfsu
