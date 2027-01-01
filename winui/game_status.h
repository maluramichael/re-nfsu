#pragma once
// Befund zum Spielordner als Text der Oberfläche, für das Setup (Prüfung selbst in
// engine/config/game_folder.h).
#include <string>

namespace nfsu::winui {

// true: alle Pflichtdateien da. message sagt in beiden Fällen, was ist.
bool describe_game_folder(const std::wstring& dir, std::wstring& message);

}  // namespace nfsu::winui
