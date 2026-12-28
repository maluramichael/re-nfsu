#include "assets/sound_spheres.h"

#include <cstddef>
#include <optional>

#include "core/hash.h"

namespace nfsu {
namespace {

constexpr size_t kRowSize = 0x20;
constexpr uint32_t kSoundTrigger = 0x10007;

std::optional<SoundSphere::Kind> kind_of(uint32_t name) {
    if (name == string_hash("LAMPPOST")) return SoundSphere::Kind::LampPost;
    if (name == string_hash("PILLAR")) return SoundSphere::Kind::Pillar;
    if (name == string_hash("INTERSECTION")) return SoundSphere::Kind::Intersection;
    return std::nullopt;
}

}  // namespace

std::vector<SoundSphere> read_sound_spheres(const ByteView& rows) {
    std::vector<SoundSphere> out;
    for (size_t o = 0; o + kRowSize <= rows.size; o += kRowSize) {
        const std::optional<SoundSphere::Kind> kind = kind_of(rows.read<uint32_t>(o + 8));
        if (!kind || rows.read<uint32_t>(o + 4) != kSoundTrigger) continue;
        out.push_back({*kind,
                       rows.read<uint32_t>(o + 0xc),
                       {rows.read<float>(o + 0x10), rows.read<float>(o + 0x14), rows.read<float>(o + 0x18)},
                       rows.read<float>(o + 0x1c)});
    }
    return out;
}

}  // namespace nfsu
