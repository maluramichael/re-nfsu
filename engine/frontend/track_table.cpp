#include "frontend/track_table.h"

#include <stdexcept>

namespace nfsu::frontend {
namespace {
constexpr uint32_t kTrackInfoTable = 0x00034201;
constexpr size_t kRowSize = 0xfc;  // Schrittweite in FUN_004ab470 (iVar1 + 0xfc)
}  // namespace

uint32_t mode_bit(RaceMode mode) {
    switch (mode) {
        case RaceMode::Circuit:
            return 0x01;
        case RaceMode::Sprint:
            return 0x04;
        case RaceMode::LapKnockout:
            return 0x40;
        case RaceMode::FreeRun:
            return 0x10;
        case RaceMode::Multiplayer:
            return 0x20;
        case RaceMode::Drag:
            return 0x02;
        case RaceMode::Drift:
            return 0x08;
    }
    return 0;
}

bool TrackInfo::allows(RaceMode mode) const {
    return (mode_mask & mode_bit(mode)) != 0;
}

std::vector<TrackInfo> load_track_table(const ChunkFile& file) {
    for (const Chunk& c : file.top_level()) {
        if (c.id != kTrackInfoTable) continue;
        if (c.payload.size % kRowSize != 0)
            throw std::runtime_error(file.name() + ": Streckentabelle ist kein Vielfaches von 0xfc Byte");
        std::vector<TrackInfo> out;
        for (size_t at = 0; at < c.payload.size; at += kRowSize) {
            const ByteView row = c.payload.sub(at, kRowSize);
            TrackInfo t;
            t.internal_name = row.read_string(0, 0x20);
            t.id = row.read<int16_t>(0x6c);
            t.mode_mask = row.read<uint32_t>(0x74);
            out.push_back(std::move(t));
        }
        return out;
    }
    throw std::runtime_error(file.name() + ": keine Streckentabelle 0x34201");
}

std::string track_name_label(int track_id) {
    return "TRACK_NAME_" + std::to_string(track_id);
}

}  // namespace nfsu::frontend
