#pragma once
// EA Trax: title, artist and album of each song. They exist only in the exe; the language files name the songs in the
// credits differently and without a number. The place ("IG"/"FE", here kFirstMenuSong) is in the same table.

namespace nfsu::audio {

struct SongInfo {
    const char* title = "";  // with the quotes the game shows
    const char* artist = "";
    const char* album = "";  // empty where the original has none
};

// Song 0..25 of the table 0x6f4d08 (Speed.exe 1.4); outside of it all texts are empty.
const SongInfo& song_info(int song);

}  // namespace nfsu::audio
