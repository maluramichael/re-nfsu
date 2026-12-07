#include "audio/playlist.h"

#include <algorithm>

namespace nfsu::audio {

MusicPlaylist::MusicPlaylist() {
    for (int k = 0; k < kSongCount; ++k)
        entries_[static_cast<size_t>(k)] = {k, k < kFirstMenuSong ? SongMode::Race : SongMode::Menu};
}

SongMode MusicPlaylist::mode(int song) const {
    for (const PlaylistEntry& e : entries_)
        if (e.song == song) return e.mode;
    return SongMode::Off;
}

void MusicPlaylist::set_mode(int song, SongMode mode) {
    for (PlaylistEntry& e : entries_)
        if (e.song == song) e.mode = mode;
}

void MusicPlaylist::move(int from, int to) {
    if (from < 0 || from >= kSongCount || to < 0 || to >= kSongCount || from == to) return;
    const auto at = entries_.begin();
    if (from < to)
        std::rotate(at + from, at + from + 1, at + to + 1);
    else
        std::rotate(at + to, at + from, at + from + 1);
}

int MusicPlaylist::next(MusicContext context) {
    const uint8_t bit = static_cast<uint8_t>(context == MusicContext::Menu ? SongMode::Menu : SongMode::Race);
    for (int tries = 0; tries < kSongCount; ++tries) {
        const PlaylistEntry& e = entries_[static_cast<size_t>(position_)];
        position_ = (position_ + 1) % kSongCount;
        if (static_cast<uint8_t>(e.mode) & bit) return e.song;
    }
    return -1;
}

}  // namespace nfsu::audio
