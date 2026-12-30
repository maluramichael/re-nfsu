#pragma once
// Spielordner des Originals: Pflichtdateien prüfen und den Ordner finden. Launcher, Setup und Test nutzen diesen
// Code gemeinsam (re-playbook HANDBUCH.md Abschnitt 11 und 12, docs/installer.md). Aufbau nach re-sacredgold
// setup/game_check.{h,cpp}, ohne Hash-Prüfung: die Engine liest nur Daten, die Version von Speed.exe ist ihr egal.
// Pfade sind ANSI wie im Rest der Engine (core/file.h).
#include <string>
#include <vector>

#include "platform/os.h"

namespace nfsu {

// Apps-Eintrag des Setups unter HKEY_CURRENT_USER und der Wert, in dem er den Spielordner merkt.
constexpr const char* kAppsKey = "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\re-nfsu";
constexpr const char* kAppsGameDirValue = "GameDir";

struct GameFolderCheck {
    bool ok = false;
    std::string missing;  // erste fehlende oder leere Pflichtdatei relativ zum Ordner, leer bei ok oder leerem Pfad
};

// Was ein Start ohne weitere Schalter wirklich öffnet (Menü und ein Rennen auf Strecke 1001 mit dem RX7).
const std::vector<const char*>& required_game_files();

GameFolderCheck check_game_folder(const std::string& dir);

// The one message for a folder that lacks a needed file: its name and what to do.
[[nodiscard]] std::string game_folder_problem(const std::string& missing);

#ifdef _WIN32
// A REG_SZ value of any length, "" if there is none.
std::string read_registry_string(HKEY root, const char* key, const char* value);
#endif

// The value "Language" of the original's registry entry, "" without one (core/language.h).
std::string installed_language();

// Der erste Kandidat, der die Prüfung besteht, sonst der erste nicht leere (damit man sieht, was dort fehlt).
std::string pick_game_folder(const std::vector<std::string>& candidates);

// Kandidaten in dieser Reihenfolge: Apps-Eintrag des Setups, Eintrag von EA, Ordner der laufenden Exe
// (nfsu.exe im Spielverzeichnis); auf dem Mac stattdessen ~/Games/nfsu (docs/macos.md). first geht allem vor (z. B.
// launcher.ini), leer = nicht gesetzt.
std::string find_game_folder(const std::string& first = "");

}  // namespace nfsu
