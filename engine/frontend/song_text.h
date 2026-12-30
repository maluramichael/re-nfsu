#pragma once
// Title, artist and album of a song as the fonts of the game can show them: on the "now playing" display (song_chyron)
// and on the EA TRAX screen (trax_screen). The songs of a music folder have any characters and any length.
#include <string>
#include <vector>

#include "frontend/font.h"

namespace nfsu::frontend {

struct SongName {
    std::string title, artist, album;  // UTF-8; a song of a music folder has no album
    std::string file;                  // name in the music folder; empty: a song of the game, shown as in the original
};

struct SongText {
    std::u16string title, artist, album;
    std::string file;  // as in SongName
};

// Room for a line in pixels of the font CONDUITMDITC_TT21I, before the scale of the text object.
struct SongFields {
    float title, artist;
};
// Chyron.fng: 207 pixels up to the end of the bar, title at scale 0.8, artist at 0.6.
constexpr SongFields kChyronFields{207 / 0.8f, 207 / 0.6f};
// EA_TRAX_Jukebox.fng: 295 pixels up to the switch of the row, title at scale 0.8, artist at 0.9.
constexpr SongFields kTraxFields{295 / 0.8f, 295 / 0.9f};

// UTF-8 as text for a FEng object. A character the font lacks becomes the letter without its accent or a plain quote or
// dash, else '?'. A text wider than `width` is cut and ends in "...".
std::u16string fit_text(const std::string& utf8, const Font& font, float width);

SongText song_text(const SongName& name, const std::vector<Font>& fonts, const SongFields& fields);

}  // namespace nfsu::frontend
