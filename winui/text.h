#pragma once
// Zeichenketten zwischen der Oberfläche (UTF-16) und der Engine (ANSI wie core/file.h) für Launcher und Setup.
// Übernommen und angepasst aus re-sacredgold launcher/main.cpp (eigener Code desselben Autors).
#include <windows.h>

#include <string>

namespace nfsu::winui {

std::wstring widen(const std::string& s, UINT codepage = CP_ACP);
std::wstring from_utf8(const std::string& s);

// false, wenn ein Zeichen in der Codepage des Systems fehlt (die Engine kann den Pfad dann nicht öffnen).
bool to_ansi(const std::wstring& w, std::string& out);

// Ohne Leerzeichen und Anführungszeichen am Rand (kopierte Pfade).
std::wstring trimmed(std::wstring s);

std::wstring window_text(HWND control);
std::wstring item_text(HWND dlg, int id);

}  // namespace nfsu::winui
