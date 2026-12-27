#include "media/movie_names.h"

#include <algorithm>

namespace nfsu::media {

std::vector<std::string> movie_name_candidates(const std::string& name, const GameLanguage& language) {
    std::vector<std::string> out;
    // The logo and the drag tutorial come once per language (table 0x6f9180): the chosen one first, English next.
    if (name == "logo_eng" || name == "eng_drag") {
        const std::string before = name == "logo_eng" ? "logo_" : "";
        const std::string after = name == "eng_drag" ? "_drag" : "";
        out = {before + language.movie + after, name};
        for (const GameLanguage& l : game_languages()) out.push_back(before + l.movie + after);
        return out;
    }
    // Story and tutorial films: German, French, Italian and Spanish put a tag in front; names with two underscores
    // lose them (02_FAN_S -> GR02FANS).
    std::string stem = name;
    if (std::count(stem.begin(), stem.end(), '_') >= 2)
        stem.erase(std::remove(stem.begin(), stem.end(), '_'), stem.end());
    const auto tagged = [&](const char* tag) { return tag + std::string(name == "drift" ? "_" : "") + stem; };
    if (*language.story_prefix) out.push_back(tagged(language.story_prefix));
    out.push_back(name);
    for (const GameLanguage& l : game_languages())
        if (*l.story_prefix) out.push_back(tagged(l.story_prefix));
    return out;
}

const std::vector<std::string>& intro_movie_names() {
    static const std::vector<std::string> names{"logo_eng", "thx_logo", "e3_title"};
    return names;
}

}  // namespace nfsu::media
