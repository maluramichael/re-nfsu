#include "media/movie_names.h"

#include <algorithm>

namespace nfsu::media {

std::vector<std::string> movie_name_candidates(const std::string& name) {
    std::vector<std::string> out{name};
    if (name == "logo_eng") {
        for (const char* lang : {"ger", "fre", "ita", "spa", "dut", "swe"}) out.push_back(std::string("logo_") + lang);
        return out;
    }
    // Story- und Erklärfilme: Deutsch, Französisch, Italienisch und Spanisch haben ein Kürzel davor; bei
    // Namen mit zwei Unterstrichen (02_FAN_S -> GR02FANS) fallen die Unterstriche weg.
    std::string stem = name;
    if (std::count(stem.begin(), stem.end(), '_') >= 2)
        stem.erase(std::remove(stem.begin(), stem.end(), '_'), stem.end());
    for (const char* prefix : {"GR", "FR", "IT", "SP"})
        out.push_back(prefix + std::string(name == "drift" ? "_" : "") + stem);
    return out;
}

const std::vector<std::string>& intro_movie_names() {
    static const std::vector<std::string> names{"logo_eng", "thx_logo", "e3_title"};
    return names;
}

}  // namespace nfsu::media
