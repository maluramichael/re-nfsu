#pragma once
// Subtitles of the movies: chunk 0x39010 of FrontEnd/FrontB.lzc (loader Speed.exe 1.4, 0x5ab640).
//   u32 entries, then per entry {u8 lines, 3 pad, lines x u32 second, lines x u32 language hash,
//   name (NUL, padded to 4)}
#include <cstdint>
#include <string>
#include <vector>

#include "core/bytes.h"

namespace nfsu {

struct SubtitleLine {
    uint32_t second = 0;  // shown once the movie is past this second
    uint32_t label = 0;   // language hash of the text
};

struct MovieSubtitles {
    std::string name;  // base name of the movie, e.g. 05_ENG, 02_FAN_s, DRIFT
    std::vector<SubtitleLine> lines;
};

// Payload of the chunk. Throws on a truncated chunk.
std::vector<MovieSubtitles> parse_movie_subtitles(ByteView payload);

// The entry of a movie, in any case (0x5ab550); nullptr if it has none.
const MovieSubtitles* find_subtitles(const std::vector<MovieSubtitles>& all, const std::string& movie);

// The text on screen this many seconds into the movie (0x5ab5a0), 0 before the first line.
uint32_t subtitle_at(const MovieSubtitles& subtitles, double seconds);

}  // namespace nfsu
