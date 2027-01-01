#pragma once
// Texts of the controls of the setup, in UTF-16.
// Übernommen und angepasst aus re-sacredgold launcher/main.cpp (eigener Code desselben Autors).
#include <windows.h>

#include <string>

namespace nfsu::winui {

// Ohne Leerzeichen und Anführungszeichen am Rand (kopierte Pfade).
std::wstring trimmed(std::wstring s);

std::wstring window_text(HWND control);
std::wstring item_text(HWND dlg, int id);

}  // namespace nfsu::winui
