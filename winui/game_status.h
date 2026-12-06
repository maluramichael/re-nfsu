#pragma once
// Befund zum Spielordner als Text der Oberfläche, für Launcher und Setup gleich (Prüfung selbst in
// engine/config/game_folder.h).
#include <string>

namespace nfsu::winui {

// true: alle Pflichtdateien da. message sagt in beiden Fällen, was ist; ansi ist der Ordner für die Engine
// (leer, wenn er sich nicht darstellen lässt).
bool describe_game_folder(const std::wstring& dir, std::string& ansi, std::wstring& message);

}  // namespace nfsu::winui
