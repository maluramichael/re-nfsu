#include "assets/character_roster.h"

namespace nfsu {
namespace {
constexpr uint32_t kRosterChunk = 0x00034a03;
constexpr size_t kRacerSize = 12, kRacers = 64, kEventSize = 44, kEvents = 128;
// Anfang der Liste je Kategorie in der Zeile (0x5a28ac..0x5a28c7): 4, 0x22, 0xe, 0x18.
constexpr size_t kListStart[kRankCategories] = {4, 0x22, 0xe, 0x18};
}  // namespace

CharacterRoster CharacterRoster::load(const ChunkFile& frontb) {
    CharacterRoster out;
    frontb.walk([&](const Chunk& c, int) {
        if (c.id != kRosterChunk) return;
        const ByteView p = c.payload;
        const size_t table = kRacers * kRacerSize;
        if (p.size < table + kEvents * kEventSize) return;
        for (size_t i = 0; i < kRacers; ++i)
            out.racers_.push_back({p.read<uint32_t>(i * kRacerSize), p.read_string(i * kRacerSize + 4, 8)});
        for (size_t e = 0; e < kEvents; ++e) {
            std::array<uint8_t, 40> map{};
            for (size_t k = 0; k < map.size(); ++k) map[k] = p.read<uint8_t>(table + e * kEventSize + 4 + k);
            out.events_.push_back(map);
        }
    });
    return out;
}

std::string CharacterRoster::name(uint8_t racer) const {
    if (racer >= racers_.size() || racers_[racer].id != racer) return std::string();
    return racers_[racer].name;
}

std::array<uint8_t, kRankRows> CharacterRoster::ranking(size_t event, int category) const {
    std::array<uint8_t, kRankRows> out{};
    if (event >= events_.size() || category < 0 || category >= kRankCategories) return out;
    // Die Liste beginnt im Original bei +4 der Zeile; map[] beginnt dort, also minus 4.
    const size_t start = kListStart[category] - 4;
    for (size_t i = 0; i < out.size(); ++i) out[i] = events_[event][start + i];
    return out;
}

}  // namespace nfsu
