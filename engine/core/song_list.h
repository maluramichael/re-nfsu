#pragma once
// The EA GAMES TRAX choice of the player: the 26 songs in play order, where each one plays, and the play mode. Plain
// data for nfsu.ini (config/game_options), the options screen (frontend/trax_screen) and the music (audio/playlist).
//
// Speed.exe 1.4 (US): list of 26 entries {song, switch} at 0x758b58, play mode 0x75892c, defaults from the
// constructor 0x4aa200 (sequential) and 0x4aa88d (order of the song table, "IG" songs in the race, "FE" in the menu).
#include <array>
#include <cstdint>
#include <string>

namespace nfsu {

constexpr int kSongCount = 26;
constexpr int kFirstMenuSong = 19;  // songs 0..18 belong to the race, 19..25 to the menus

enum class SongMode : uint8_t { Off = 0, Menu = 1, Race = 2, All = 3 };

struct SongEntry {
    int song = 0;  // 0..25
    SongMode mode = SongMode::Off;
    bool operator==(const SongEntry& o) const { return song == o.song && mode == o.mode; }
};

struct SongList {
    SongList();  // defaults of the game

    std::array<SongEntry, kSongCount> entries{};  // in play order
    bool random = false;                          // SEQUENTIAL or RANDOM

    bool operator==(const SongList& o) const { return entries == o.entries && random == o.random; }
};

// Entries as text: "1 race, 20 menu, 3 off, 4 all". Songs count from 1, all 26 in play order.
std::string format_songs(const SongList& list);
// false, with the list unchanged, unless every song occurs exactly once with a known switch. Leaves the play mode.
bool parse_songs(const std::string& text, SongList& list);

}  // namespace nfsu
