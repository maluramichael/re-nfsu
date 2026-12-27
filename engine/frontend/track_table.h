#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"

namespace nfsu::frontend {

// Quick-Race-Modi, Werte wie QuickRace_Mode [0x777cc8] in Speed.exe (Caliko06 names_frontend.tsv 0x777cc8:
// 0 circuit, 1 sprint, 2 lap KO, 3 free run, 4 multiplayer, 5 drag, 6 drift).
enum class RaceMode : int {
    Circuit = 0,
    Sprint = 1,
    LapKnockout = 2,
    FreeRun = 3,
    Multiplayer = 4,
    Drag = 5,
    Drift = 6
};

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

    bool allows(RaceMode mode) const;
};

// Bit der Modusmaske je Modus, FUN_004ab470 (Speed.exe 0x4ab470): Fall 0 -> 1, 1 -> 4, 2 -> 0x40,
// 3 -> 0x10, 4 -> 0x20, 5 -> 2, 6 -> 8.
uint32_t mode_bit(RaceMode mode);

std::vector<TrackInfo> load_track_table(const ChunkFile& file);

// Labelname des Streckennamens im Sprachtext: "TRACK_NAME_<id>" (Caliko06 frontend_menu.md, WORLD-Zeile).
std::string track_name_label(int track_id);

}  // namespace nfsu::frontend
