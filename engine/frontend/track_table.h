#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "game/quick_race.h"

namespace nfsu::frontend {

using RaceMode = QuickRaceMode;

// Eine Zeile der Streckentabelle (Chunk 0x34201 in Global/GLOBALB.BUN, 0xfc Byte je Strecke, 31 Zeilen).
// +0x00 interner Name ("CT1 - Market St."), +0x6c s16 Strecken-Nummer (Caliko06 frontend_menu.md:
// "movsx word [node.row + 0x6c] (track id)"), +0x74 u32 Modusmaske (FUN_004ab470, siehe mode_bit).
struct TrackInfo {
    std::string internal_name;
    int id = 0;
    uint32_t mode_mask = 0;
    // What the track selection shows without a record of the player, per direction (0x4bad3f, 0x4bada3; 0 = forward):
    // lap in ticks of 1/4000 s (from the ms at +0x7c, +0x80) and drift points (+0x84, +0x88). The magazine rule
    // 0x4aa0d9 reads the same fields the other way round (assets/track_data.h).
    int32_t default_lap_ticks[2] = {};
    int32_t default_points[2] = {};
    uint32_t length_m = 0;  // +0x78, only the sprints have one
    uint32_t region = 0;    // +0xa0, order of the track selection (0x4b9fd0)

    bool allows(RaceMode mode) const;
};

// Bit der Modusmaske je Modus, FUN_004ab470 (Speed.exe 0x4ab470): Fall 0 -> 1, 1 -> 4, 2 -> 0x40,
// 3 -> 0x10, 4 -> 0x20, 5 -> 2, 6 -> 8.
uint32_t mode_bit(RaceMode mode);

std::vector<TrackInfo> load_track_table(const ChunkFile& file);

// Labelname des Streckennamens im Sprachtext: "TRACK_NAME_<id>" (Caliko06 frontend_menu.md, WORLD-Zeile).
std::string track_name_label(int track_id, bool reverse = false);

// One place of the track selection.
struct TrackEntry {
    int id = 0;
    bool reverse = false;
};
// The list of a mode (0x4ba100, 0x4b9fd0): all tracks forward, then all in reverse, both by region. Drift has no
// reverse tracks.
std::vector<TrackEntry> quick_race_tracks(const std::vector<TrackInfo>& tracks, RaceMode mode);

}  // namespace nfsu::frontend
