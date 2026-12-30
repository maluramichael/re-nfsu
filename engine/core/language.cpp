#include "core/language.h"

#include <cctype>

#include "core/file.h"
#include "core/log.h"

namespace nfsu {
namespace {

std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

}  // namespace

const std::vector<GameLanguage>& game_languages() {
    static const std::vector<GameLanguage> languages = {
        {"English", "eng", "", TimeStyle::Points},   {"French", "fre", "FR", TimeStyle::Quotes},
        {"German", "ger", "GR", TimeStyle::Colons},  {"Italian", "ita", "IT", TimeStyle::Quotes},
        {"Spanish", "spa", "SP", TimeStyle::Colons}, {"Dutch", "dut", "", TimeStyle::Points},
        {"Swedish", "swe", "", TimeStyle::Colons},   {"Korean", "eng", "", TimeStyle::Points},
        {"Chinese", "eng", "", TimeStyle::Points},
    };
    return languages;
}

bool shows_movie_subtitles(const GameLanguage& language) {
    return !*language.story_prefix && std::string(language.name) != "English";
}

const GameLanguage* find_language(const std::string& text) {
    // "English UK" and "Chinese (Traditional)": the first word names the language.
    const std::string word = lower(text.substr(0, text.find(' ')));
    for (const GameLanguage& l : game_languages())
        if (word == lower(l.name)) return &l;
    return nullptr;
}

const GameLanguage& pick_language(const std::string& game_dir, const std::string& setting,
                                  const std::string& installed) {
    const auto has_texts = [&](const GameLanguage* l) {
        return l && file_exists(path_join(path_join(game_dir, "Languages"), std::string(l->name) + ".bin"));
    };
    const auto has_speech = [&](const GameLanguage& l) {
        return file_exists(
            path_join(path_join(game_dir, "SpeechStreams"), std::string("STRM_") + l.name + "_Speech_MB.ast"));
    };
    for (const std::string& text : {setting, installed}) {
        const GameLanguage* l = find_language(text);
        if (has_texts(l)) return *l;
        if (l) log_line("Language: Languages/%s.bin is missing, left out", l->name);
    }
    const GameLanguage& english = game_languages().front();
    if (has_speech(english)) return english;
    for (const GameLanguage& l : game_languages())
        if (has_speech(l) && has_texts(&l)) return l;
    return english;
}

}  // namespace nfsu
