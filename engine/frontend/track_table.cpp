#include "frontend/track_table.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace nfsu::frontend {
namespace {
constexpr uint32_t kTrackInfoTable = 0x00034201;
constexpr size_t kRowSize = 0xfc;    // Schrittweite in FUN_004ab470 (iVar1 + 0xfc)
constexpr float kTicksPerMs = 4.0f;  // 0x6cc908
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
        case RaceMode::SeveralTracks:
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
            t.length_m = row.read<uint32_t>(0x78);
            t.region = row.read<uint32_t>(0xa0);
            for (size_t k = 0; k < 2; ++k) {
                t.default_lap_ticks[k] = int32_t(std::lround(row.read<float>(0x7c + 4 * k) * kTicksPerMs));
                t.default_points[k] = row.read<int32_t>(0x84 + 4 * k);
            }
            out.push_back(std::move(t));
        }
        return out;
    }
    throw std::runtime_error(file.name() + ": keine Streckentabelle 0x34201");
}

std::string track_name_label(int track_id, bool reverse) {
    return (reverse ? "REVERSE_TRACK_NAME_" : "TRACK_NAME_") + std::to_string(track_id);
}

std::vector<TrackEntry> quick_race_tracks(const std::vector<TrackInfo>& tracks, RaceMode mode) {
    std::vector<const TrackInfo*> sorted;
    for (const TrackInfo& t : tracks)
        if (t.allows(mode)) sorted.push_back(&t);
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const TrackInfo* a, const TrackInfo* b) { return a->region < b->region; });
    std::vector<TrackEntry> out;
    out.reserve(2 * sorted.size());
    for (const TrackInfo* t : sorted) out.push_back({t->id, false});
    for (const TrackInfo* t : sorted)
        if (!t->allows(RaceMode::Drift)) out.push_back({t->id, true});
    return out;
}

}  // namespace nfsu::frontend
