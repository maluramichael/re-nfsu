#pragma once
// Fehlermeldung als Fenster, wenn das Programm ohne Konsole startet und sonst nur das Log hätte.
#include <string>

namespace nfsu {

void show_error_box(const std::string& title, const std::string& text);

}  // namespace nfsu
