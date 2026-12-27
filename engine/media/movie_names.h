#pragma once
// Dateinamen der Filme. Code und Eventdaten nennen die englischen Grundnamen ("logo_eng", "thx_logo",
// "e3_title", "05_ENG", "02_FAN_S"); auf der Platte liegen je nach Sprache andere Namen. Das Original übersetzt
// über eine Tabelle (GetLocalizedLogoMovie 0x59fd70 -> Movies\<name>.mad, MoviePlayer::BuildPath 0x4f57a0).
// Statt die Tabelle zu übernehmen, steht hier ihr Bildungsmuster; genommen wird, was es als Datei gibt.
#include <string>
#include <vector>

#include "config/language.h"

namespace nfsu::media {

// Possible file names without folder and ".mad", best first: the chosen language, English, the others.
std::vector<std::string> movie_name_candidates(const std::string& name,
                                               const GameLanguage& language = game_languages().front());

// Vorspann in der europäischen Fassung: EA-Logo, THX, Titelfilm. Zwischen THX und Titelfilm zeigt das Original
// den Hinweisbildschirm LS_Disclaimer_PC.fng (Tabelle 0x6fa1bc, Bildschirmfolge ab 0x4de1e0).
const std::vector<std::string>& intro_movie_names();

}  // namespace nfsu::media
