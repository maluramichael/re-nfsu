#pragma once
// Reiter "Sound and game" und "Controls" des Launchers. Die Felder entstehen aus config/game_options.h
// (option_fields), so hat jeder Schlüssel des OPTIONS-Menüs in nfsu.ini ein Bedienelement.
#include <windows.h>

#include <string>

#include "config/game_options.h"

namespace nfsu::launcher {

// Legt die Felder auf den leeren Seiten an: Auswahlfelder auf die erste, Belegungszeilen auf die zweite.
void create_option_fields(HWND sound_page, HWND controls_page);
void show_options(HWND sound_page, HWND controls_page, const GameOptions& options);
// Leer, wenn alle Werte gelten und in options stehen, sonst eine englische Meldung zum ersten schlechten Wert.
std::wstring read_options(HWND sound_page, HWND controls_page, GameOptions& options);

}  // namespace nfsu::launcher
