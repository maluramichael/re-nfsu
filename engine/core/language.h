#pragma once
// The languages the game ships and the one a run plays in. The original takes it from the value "Language" of its
// registry key (Speed.exe 1.4, 0x401290) and knows these nine (table 0x704310). Every copy carries the texts of all of
// them (Languages/<name>.bin), speech and movies only of its own.
#include <string>
#include <vector>

#include "core/race_time.h"

namespace nfsu {

struct GameLanguage {
    const char* name;          // Languages/<name>.bin and SpeechStreams/STRM_<name>_Speech_MB.ast
    const char* movie;         // logo_<movie>.mad and <movie>_drag.mad
    const char* story_prefix;  // GR01_DAY.mad; "" where the story movies have no files of their own
    TimeStyle time_style;
};

// The original prints subtitles under its movies for the languages 5 to 8, Dutch, Swedish, Korean and Chinese: those
// without speech in the story movies of their own (Speed.exe 1.4, 0x4e8420).
bool shows_movie_subtitles(const GameLanguage& language);

// In the order of the original, English first.
const std::vector<GameLanguage>& game_languages();

// The language a text names, in any case, also as the original writes it into the registry ("English US",
// "Chinese (Traditional)"). nullptr if it names none, so for "auto" too.
const GameLanguage* find_language(const std::string& text);

// The language of a run. setting: "auto" or a name. installed: what the registry of the original says, may be empty.
// The setting wins, then the registry, then the speech bank the copy has (a folder copied without its registry entry),
// then English. A language without its text file in the folder is passed over.
const GameLanguage& pick_language(const std::string& game_dir, const std::string& setting,
                                  const std::string& installed);

}  // namespace nfsu
