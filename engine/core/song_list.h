#pragma once
// The EA GAMES TRAX choice of the player: the 26 songs in play order, where each one plays, and the play mode. Plain
// data for nfsu.ini (config/game_options), the options screen (frontend/trax_screen) and the music (audio/playlist).
// The songs of a music folder (audio/own_music) take their place in a list of any length.
//
// Speed.exe 1.4 (US): list of 26 entries {song, switch} at 0x758b58, play mode 0x75892c, defaults from the
// constructor 0x4aa200 (sequential) and 0x4aa88d (order of the song table, "IG" songs in the race, "FE" in the menu).
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace nfsu {

constexpr int kSongCount = 26;
constexpr int kFirstMenuSong = 19;  // songs 0..18 belong to the race, 19..25 to the menus

enum class SongMode : uint8_t { Off = 0, Menu = 1, Race = 2, All = 3 };

struct SongEntry {
    int song = 0;  // 0..25, or the number of the file in the music folder
    SongMode mode = SongMode::Off;
    bool operator==(const SongEntry& o) const { return song == o.song && mode == o.mode; }
};

struct SongList {
    SongList();  // defaults of the game

    std::vector<SongEntry> entries;  // in play order
    bool random = false;             // SEQUENTIAL or RANDOM
    bool own = false;                // files of the music folder: always random, their order means nothing

    bool operator==(const SongList& o) const { return entries == o.entries && random == o.random && own == o.own; }
};

// Entries as text: "1 race, 20 menu, 3 off, 4 all". Songs count from 1, all 26 in play order.
std::string format_songs(const SongList& list);
// false, with the list unchanged, unless every song occurs exactly once with a known switch. Leaves the play mode.
bool parse_songs(const std::string& text, SongList& list);

// Where the songs of the music folder play, by file name. A file that is not named here is on All.
using OwnSongModes = std::map<std::string, SongMode>;

SongList own_song_list(const std::vector<std::string>& files, const OwnSongModes& modes);
// "off Loud.mp3 | menu Quiet.mp3". Characters with a meaning in this line or in nfsu.ini are written as %23.
std::string format_own_songs(const OwnSongModes& modes);
// false, with the modes unchanged, if an entry has no known switch or no name.
bool parse_own_songs(const std::string& text, OwnSongModes& modes);

}  // namespace nfsu
