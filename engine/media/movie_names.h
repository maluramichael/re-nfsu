#pragma once
// Dateinamen der Filme. Code und Eventdaten nennen die englischen Grundnamen ("logo_eng", "thx_logo",
// "e3_title", "05_ENG", "02_FAN_S"); auf der Platte liegen je nach Sprache andere Namen. Das Original übersetzt
// über eine Tabelle (GetLocalizedLogoMovie 0x59fd70 -> Movies\<name>.mad, MoviePlayer::BuildPath 0x4f57a0).
// Statt die Tabelle zu übernehmen, steht hier ihr Bildungsmuster; genommen wird, was es als Datei gibt.
#include <string>
#include <vector>

#include "core/language.h"

namespace nfsu::media {

// Possible file names without folder and ".mad", best first: the chosen language, English, the others.
std::vector<std::string> movie_name_candidates(const std::string& name,
                                               const GameLanguage& language = game_languages().front());

// The path of the first of these files that lies in folder. "" and a line in the log if the copy has none: not every
// edition has every movie, the game goes on without it.
[[nodiscard]] std::string find_movie(const std::string& folder, const std::string& name, const GameLanguage& language);

}  // namespace nfsu::media
