#pragma once
// Bindung der Bedienelemente an die Daten des Launchers: Startschalter (Reiter Entwickler) und Anzeige aus
// nfsu.ini (Reiter Spiel und Grafik).
#include <windows.h>

#include <string>

#include "launcher_logic.h"

namespace nfsu::launcher {

// Auswahllisten füllen. false, wenn ein Schalter aus engine_switches() kein Bedienelement hat.
bool setup_controls(HWND game_page, HWND video_page, HWND dev_page);

// Autos und Strecken des Spielordners in die Auswahlfelder (leer bei leerem oder falschem Ordner).
void fill_game_lists(HWND dev_page, const std::string& game_dir);

void show_switches(HWND dev_page, const SwitchValues& values);
SwitchValues read_switches(HWND dev_page);

void show_settings(HWND game_page, HWND video_page, const Settings& settings);
// false, wenn Breite oder Höhe nicht gehen (settings bleibt dann unverändert).
bool read_settings(HWND game_page, HWND video_page, Settings& settings);

// Bei "randlos" oder "exklusiv" gilt dieser Modus auch für Alt+Enter, die zweite Auswahl ist dann gesperrt.
void update_fullscreen_choice(HWND video_page);

}  // namespace nfsu::launcher
