#pragma once
// Einträge des internen Menüs (docs/module-menu.md, Playbook Abschnitt 37) als Daten: Reiter Interface, Graphics,
// Sound, Game, Controls, Saves. Die Werte stehen in Settings (nfsu.ini); settings_store() verbindet sie mit dem
// Gerüst re::menu::Menu aus anvil. Reine Daten ohne Fenster und Grafik, damit ein Test alles ohne Spiel prüft.
#include <string>
#include <string_view>
#include <vector>

#include "config/settings.h"
#include "re/menu.h"

namespace nfsu {

// Die Zeilen des Menüs. section ist überall "nfsu" (die ini kennt keine Abschnitte), key der Schlüssel in nfsu.ini,
// außer bei den Zeilen mit key == nullptr (Aktionen).
const std::vector<re::menu::Entry>& internal_menu_entries();

// Beschriftung (englisch wie der Launcher) zu einer id aus internal_menu_entries(); Reiter und Auswahlnamen stehen
// für sich selbst.
std::string internal_menu_label(std::string_view id);

// Liest und schreibt Settings über die Schlüssel der ini. Die Werte der Menüzeilen (Toggle 0/1, Choice-Namen, Tasten
// als Name der ersten Taste) werden hier in die der ini übersetzt. s muss den Speicher überleben.
re::menu::Store settings_store(Settings& s);

// Rows of the Teleporter tab, shown only with cheats on: what the player has after the jump, a career event and a
// track to jump to (names from the game data, kept alive by the caller, not empty), and their two actions. Nothing of
// it is stored in the ini.
std::vector<re::menu::Entry> teleporter_entries(const std::vector<const char*>& events,
                                                const std::vector<const char*>& tracks);

// Hooks mit Beschriftung und Tastennamen; act ruft der Aufrufer selbst ein.
re::menu::Hooks internal_menu_hooks();

}  // namespace nfsu
