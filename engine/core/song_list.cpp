#include "core/song_list.h"

#include <algorithm>
#include <sstream>

namespace nfsu {
namespace {

constexpr const char* kModeNames[] = {"off", "menu", "race", "all"};  // in the order of SongMode

}  // namespace

SongList::SongList() {
    for (int k = 0; k < kSongCount; ++k)
        entries[size_t(k)] = {k, k < kFirstMenuSong ? SongMode::Race : SongMode::Menu};
}

std::string format_songs(const SongList& list) {
    std::string out;
    for (const SongEntry& e : list.entries)
        out += (out.empty() ? "" : ", ") + std::to_string(e.song + 1) + " " + kModeNames[size_t(e.mode)];
    return out;
}

bool parse_songs(const std::string& text, SongList& list) {
    std::array<SongEntry, kSongCount> entries{};
    std::array<bool, kSongCount> seen{};
    size_t count = 0;
    std::istringstream in(text);
    for (std::string item; std::getline(in, item, ',');) {
        std::istringstream words(item);
        int number = 0;
        std::string mode, rest;
        if (!(words >> number >> mode) || (words >> rest)) return false;
        const auto* const name = std::find(std::begin(kModeNames), std::end(kModeNames), mode);
        if (number < 1 || number > kSongCount || name == std::end(kModeNames) || seen[size_t(number - 1)]) return false;
        seen[size_t(number - 1)] = true;
        entries[count++] = {number - 1, SongMode(name - std::begin(kModeNames))};
    }
    if (count != entries.size()) return false;
    list.entries = entries;
    return true;
}

}  // namespace nfsu
