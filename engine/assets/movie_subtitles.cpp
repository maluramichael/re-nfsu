#include "assets/movie_subtitles.h"

#include <algorithm>
#include <cctype>

namespace nfsu {

std::vector<MovieSubtitles> parse_movie_subtitles(ByteView payload) {
    std::vector<MovieSubtitles> out;
    const uint32_t entries = payload.read<uint32_t>(0);
    size_t pos = 4;
    for (uint32_t e = 0; e < entries; ++e) {
        MovieSubtitles s;
        const size_t lines = payload.read<uint8_t>(pos);
        pos += 4;
        for (size_t i = 0; i < lines; ++i)
            s.lines.push_back({payload.read<uint32_t>(pos + i * 4), payload.read<uint32_t>(pos + (lines + i) * 4)});
        pos += lines * 8;
        while (const char c = payload.read<char>(pos + s.name.size())) s.name += c;
        pos += align_up(s.name.size() + 1, 4);
        out.push_back(std::move(s));
    }
    return out;
}

const MovieSubtitles* find_subtitles(const std::vector<MovieSubtitles>& all, const std::string& movie) {
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    for (const MovieSubtitles& s : all)
        if (std::equal(s.name.begin(), s.name.end(), movie.begin(), movie.end(), same)) return &s;
    return nullptr;
}

uint32_t subtitle_at(const MovieSubtitles& subtitles, double seconds) {
    uint32_t label = 0;
    for (const SubtitleLine& line : subtitles.lines) {
        if (!(seconds > line.second)) break;
        label = line.label;
    }
    return label;
}

}  // namespace nfsu
