#include "core/song_list.h"

#include <algorithm>
#include <array>
#include <optional>
#include <sstream>
#include <utility>

namespace nfsu {
namespace {

constexpr const char* kModeNames[] = {"off", "menu", "race", "all"};  // in the order of SongMode

std::optional<SongMode> parse_mode(const std::string& name) {
    const auto* const found = std::find(std::begin(kModeNames), std::end(kModeNames), name);
    if (found == std::end(kModeNames)) return std::nullopt;
    return SongMode(found - std::begin(kModeNames));
}

// '#' and ';' start a comment in nfsu.ini, '|' separates the entries.
std::string escaped(const std::string& name) {
    constexpr const char* kHex = "0123456789ABCDEF";
    std::string out;
    for (const char c : name) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte >= 0x20 && std::string("#;|%").find(c) == std::string::npos)
            out += c;
        else
            out += {'%', kHex[byte >> 4], kHex[byte & 15]};
    }
    return out;
}

std::string unescaped(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const std::string hex = text[i] == '%' ? text.substr(i + 1, 2) : std::string();
        if (hex.size() == 2 && hex.find_first_not_of("0123456789ABCDEFabcdef") == std::string::npos) {
            out += static_cast<char>(std::stoi(hex, nullptr, 16));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

}  // namespace

SongList::SongList() {
    entries.reserve(kSongCount);
    for (int k = 0; k < kSongCount; ++k) entries.push_back({k, k < kFirstMenuSong ? SongMode::Race : SongMode::Menu});
}

std::string format_songs(const SongList& list) {
    std::string out;
    for (const SongEntry& e : list.entries)
        out += (out.empty() ? "" : ", ") + std::to_string(e.song + 1) + " " + kModeNames[size_t(e.mode)];
    return out;
}

bool parse_songs(const std::string& text, SongList& list) {
    std::vector<SongEntry> entries;
    std::array<bool, kSongCount> seen{};
    std::istringstream in(text);
    for (std::string item; std::getline(in, item, ',');) {
        std::istringstream words(item);
        int number = 0;
        std::string word, rest;
        if (!(words >> number >> word) || (words >> rest)) return false;
        const std::optional<SongMode> mode = parse_mode(word);
        if (number < 1 || number > kSongCount || !mode || seen[size_t(number - 1)]) return false;
        seen[size_t(number - 1)] = true;
        entries.push_back({number - 1, *mode});
    }
    if (entries.size() != kSongCount) return false;
    list.entries = std::move(entries);
    return true;
}

SongList own_song_list(const std::vector<std::string>& files, const OwnSongModes& modes) {
    SongList list;
    list.own = list.random = true;
    list.entries.clear();
    list.entries.reserve(files.size());
    for (const std::string& file : files) {
        const auto found = modes.find(file);
        list.entries.push_back({int(list.entries.size()), found == modes.end() ? SongMode::All : found->second});
    }
    return list;
}

std::string format_own_songs(const OwnSongModes& modes) {
    std::string out;
    for (const auto& [file, mode] : modes)
        out += (out.empty() ? "" : " | ") + std::string(kModeNames[size_t(mode)]) + " " + escaped(file);
    return out;
}

bool parse_own_songs(const std::string& text, OwnSongModes& modes) {
    OwnSongModes read;
    std::istringstream in(text);
    for (std::string item; std::getline(in, item, '|');) {
        const size_t word = item.find_first_not_of(' ');
        const size_t gap = word == std::string::npos ? word : item.find(' ', word);
        if (gap == std::string::npos) return false;
        const std::optional<SongMode> mode = parse_mode(item.substr(word, gap - word));
        const size_t last = item.find_last_not_of(' ');
        if (!mode || last <= gap) return false;
        read[unescaped(item.substr(gap + 1, last - gap))] = *mode;
    }
    modes = std::move(read);
    return true;
}

}  // namespace nfsu
