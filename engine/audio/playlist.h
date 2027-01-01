#pragma once
// EA Trax: which song plays in the menu and in the race. Logic only, no device and no files.
//
// From Speed.exe 1.4 (US), docs/module-audio/music.md "EA Trax":
//   Two masks hold the songs still to play, 0x758930 menu and 0x758934 race, built from the list (0x520e90). A song
//   that starts leaves its mask (0x53cc6c, 0x53ccba), an empty mask is built again: every song plays once per round.
//   Sequential (0x53c3a0): from the remembered place in order, songs outside the mask are skipped. After 26 tries the
//   music stays off. Menu and race share the place (+0xf8).
//   Random: the picker 0x539dd0 draws from the same masks.
//   A song listened to in the options does not leave its mask; the place goes behind its number (0x53bf0b, 0x53c6e2).
// The songs of the music folder (SongList::own) are ours: always random, menu and race share the round, and no song
// comes twice in a row as long as there is another one.
#include <cstdint>
#include <vector>

#include "audio/game_sounds.h"
#include "core/song_list.h"

namespace nfsu::audio {

enum class MusicContext { Menu, Race };

class MusicPlaylist {
public:
    explicit MusicPlaylist(uint32_t seed = 1) : random_(seed ? seed : 1) { fill(); }

    const SongList& list() const { return list_; }
    // The player's choice. A changed list starts new rounds, the place stays.
    void set_list(const SongList& list);
    SongMode mode(int song) const;

    // Next song for the place, -1 if none is switched on.
    int next(MusicContext context);
    // This song is listened to in the options.
    void previewed(int song);

private:
    static bool plays(SongMode mode, MusicContext context);
    void fill();
    void fill(MusicContext context);
    std::vector<int>& left(MusicContext context) { return left_[static_cast<int>(context)]; }
    int next_random(MusicContext context);
    int next_own(MusicContext context);
    // A random one of the songs still to play, not `except` if there is another.
    int draw(const std::vector<int>& songs, int except);

    SongList list_;
    std::vector<int> left_[2];  // songs still to play in this round, ascending, per MusicContext
    int position_ = 0;
    int last_ = -1;  // the song heard last
    uint32_t random_;
};

}  // namespace nfsu::audio
