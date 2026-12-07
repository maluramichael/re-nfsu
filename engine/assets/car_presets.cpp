#include "assets/car_presets.h"

#include <stdexcept>

#include "core/hash.h"

namespace nfsu {
namespace {
constexpr uint32_t kPresetRides = 0x00030220;
constexpr size_t kRowSize = 0x408;
constexpr size_t kPairs = 120;

std::string upper(std::string s) {
    for (char& c : s)
        if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    return s;
}
}  // namespace

std::vector<CarPreset> load_car_presets(const ChunkFile& frontb) {
    std::vector<CarPreset> out;
    frontb.walk([&](const Chunk& c, int) {
        if (c.id != kPresetRides) return;
        const ByteView p = c.payload;
        if (p.size % kRowSize) throw std::runtime_error(frontb.name() + ": Presets 0x30220 nicht in 0x408-Schritten");
        for (size_t o = 0; o < p.size; o += kRowSize) {
            CarPreset preset;
            preset.car = p.read_string(o + 8, 0x20);
            preset.key = p.read_string(o + 0x28, 0x20);
            preset.hash = string_hash(upper(preset.key));
            for (size_t k = 0; k < kPairs; ++k) {
                const uint32_t slot = p.read<uint32_t>(o + 0x48 + 8 * k);
                const uint32_t part = p.read<uint32_t>(o + 0x4c + 8 * k);
                // 0x4b2a4b: den Haubenaufkleber (Slot 19) setzt ApplyToRide nie ein.
                if (part != 0 && slot < 0x100 && slot != 19) preset.parts.push_back({uint8_t(slot), part});
            }
            out.push_back(std::move(preset));
        }
    });
    return out;
}

const CarPreset* find_car_preset(const std::vector<CarPreset>& presets, uint32_t hash) {
    for (const CarPreset& p : presets)
        if (p.hash == hash) return &p;
    return nullptr;
}

}  // namespace nfsu
