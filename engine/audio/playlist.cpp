#include "audio/playlist.h"

#include <algorithm>

namespace nfsu::audio {

bool MusicPlaylist::plays(SongMode mode, MusicContext context) {
    const SongMode bit = context == MusicContext::Menu ? SongMode::Menu : SongMode::Race;
    return (static_cast<unsigned>(mode) & static_cast<unsigned>(bit)) != 0;
}

void MusicPlaylist::fill(MusicContext context) {
    std::vector<int>& songs = left(context);
    songs.clear();
    for (const SongEntry& e : list_.entries)
        if (plays(e.mode, context)) songs.push_back(e.song);
    std::sort(songs.begin(), songs.end());
}

void MusicPlaylist::fill() {
    fill(MusicContext::Menu);
    fill(MusicContext::Race);
}

void MusicPlaylist::set_list(const SongList& list) {
    if (list == list_) return;
    if (list.entries.size() != list_.entries.size() || list.own != list_.own) {  // other songs
        position_ = 0;
        last_ = -1;
    }
    list_ = list;
    fill();
}

SongMode MusicPlaylist::mode(int song) const {
    for (const SongEntry& e : list_.entries)
        if (e.song == song) return e.mode;
    return SongMode::Off;
}

void MusicPlaylist::previewed(int song) {
    if (!list_.entries.empty()) position_ = (song + 1) % int(list_.entries.size());
    last_ = song;
}

int MusicPlaylist::next(MusicContext context) {
    if (list_.own) return next_own(context);
    std::vector<int>& songs = left(context);
    if (songs.empty()) fill(context);
    if (songs.empty()) return -1;
    if (list_.random) return next_random(context);
    const int count = int(list_.entries.size());
    for (int tries = 0; tries < count; ++tries) {
        const int song = list_.entries[static_cast<size_t>(position_)].song;
        position_ = (position_ + 1) % count;
        const auto found = std::find(songs.begin(), songs.end(), song);
        if (found == songs.end()) continue;
        songs.erase(found);
        return song;
    }
    return -1;
}

int MusicPlaylist::draw(const std::vector<int>& songs, int except) {
    random_ ^= random_ << 13;  // xorshift
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    std::vector<int> choice = songs;
    if (choice.size() > 1) choice.erase(std::remove(choice.begin(), choice.end(), except), choice.end());
    return choice[random_ % choice.size()];
}

int MusicPlaylist::next_random(MusicContext context) {
    std::vector<int>& songs = left(context);
    const int song = draw(songs, -1);
    songs.erase(std::find(songs.begin(), songs.end(), song));
    return song;
}

int MusicPlaylist::next_own(MusicContext context) {
    std::vector<int>& songs = left(context);
    // Only the song just listened to in the options is left: it does not play again, the next round starts.
    if (songs.empty() || (songs.size() == 1 && songs[0] == last_)) {
        fill(context);
        // A song of both places counts for both, so their rounds start together.
        const MusicContext other = context == MusicContext::Menu ? MusicContext::Race : MusicContext::Menu;
        if (left(other).empty()) fill(other);
    }
    if (songs.empty()) return -1;
    last_ = draw(songs, last_);
    for (std::vector<int>& round : left_) round.erase(std::remove(round.begin(), round.end(), last_), round.end());
    return last_;
}

}  // namespace nfsu::audio
