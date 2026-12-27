#include "audio/playlist.h"

#include <algorithm>

namespace nfsu::audio {

bool MusicPlaylist::plays(SongMode mode, MusicContext context) {
    const SongMode bit = context == MusicContext::Menu ? SongMode::Menu : SongMode::Race;
    return (static_cast<unsigned>(mode) & static_cast<unsigned>(bit)) != 0;
}

void MusicPlaylist::fill(MusicContext context) {
    uint32_t& left = left_[static_cast<int>(context)];
    left = 0;
    for (const SongEntry& e : list_.entries)
        if (plays(e.mode, context)) left |= 1u << e.song;
}

void MusicPlaylist::fill() {
    fill(MusicContext::Menu);
    fill(MusicContext::Race);
}

void MusicPlaylist::set_list(const SongList& list) {
    if (list == list_) return;
    list_ = list;
    fill();
}

SongMode MusicPlaylist::mode(int song) const {
    for (const SongEntry& e : list_.entries)
        if (e.song == song) return e.mode;
    return SongMode::Off;
}

int MusicPlaylist::next(MusicContext context) {
    uint32_t& left = left_[static_cast<int>(context)];
    if (left == 0) fill(context);
    if (left == 0) return -1;
    if (list_.random) return next_random(context);
    for (int tries = 0; tries < kSongCount; ++tries) {
        const int song = list_.entries[static_cast<size_t>(position_)].song;
        position_ = (position_ + 1) % kSongCount;
        if ((left & (1u << song)) == 0) continue;
        left &= ~(1u << song);
        return song;
    }
    return -1;
}

int MusicPlaylist::next_random(MusicContext context) {
    uint32_t& left = left_[static_cast<int>(context)];
    random_ ^= random_ << 13;  // xorshift
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    uint32_t count = 0;
    for (uint32_t m = left; m != 0; m &= m - 1) ++count;
    int skip = static_cast<int>(random_ % (std::max)(count, 1u));
    int song = 0;
    while ((left & (1u << song)) == 0 || skip-- > 0) ++song;
    left &= ~(1u << song);
    return song;
}

}  // namespace nfsu::audio
