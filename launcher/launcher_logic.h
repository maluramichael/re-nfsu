#pragma once
// Logik des Launchers ohne Fenster (docs/launcher.md), geprüft in tests/test_launcher.cpp: die Startschalter von
// nfsu.exe, ihre Prüfung, die Kommandozeile und launcher.ini. Die Einstellungen mit Schlüssel in nfsu.ini liest und
// schreibt der Launcher mit engine/config/settings, den Spielordner prüft engine/config/game_folder.
// Aufbau nach re-sacredgold launcher/launcher_logic.{h,cpp} (eigener Code desselben Autors).
#include <map>
#include <string>
#include <vector>

#include "config/settings.h"

namespace nfsu::launcher {

enum class SwitchKind {
    Flag,    // ohne Wert
    Choice,  // einer der Werte aus choices
    Whole,   // ganze Zahl von min bis max
    Number,  // Zahl von min bis max, Komma gilt wie Punkt
    Text,    // freier Text
    Camera,  // x,y,z,kurs,neigung
    Keys,    // Menütasten mit Komma dazwischen
};

// Ein Startschalter von nfsu.exe ohne Schlüssel in nfsu.ini. Der Launcher hat für jeden ein Bedienelement.
struct SwitchInfo {
    const char* name;  // ohne "-"
    SwitchKind kind;
    const char* choices;  // Choice: mit '|' getrennt
    double min, max;      // Whole und Number
};

// In der Reihenfolge, in der sie auf der Kommandozeile stehen.
const std::vector<SwitchInfo>& engine_switches();

// Schalter, die der Launcher über andere Felder abdeckt: -data (Spielordner) und die Anzeige aus nfsu.ini.
const std::vector<const char*>& covered_switches();
// Switches for a single start: on the command line, but never written to or read from launcher.ini. Remembered, they
// would make the next "Play" start invisibly or end by itself.
const std::vector<const char*>& one_time_switches();
// Schlüssel von nfsu.ini, für die der Launcher ein Bedienelement hat.
const std::vector<const char*>& covered_ini_keys();

// Gesetzte Schalter: Name ohne "-" -> Wert (Flag: "1"). Leere Werte zählen als nicht gesetzt.
using SwitchValues = std::map<std::string, std::string>;

// Leer, wenn die Engine alle Werte annimmt, sonst eine Meldung (UTF-8) zum ersten schlechten Wert.
std::string check_switches(const SwitchValues& values);

// Ein Argument so, wie es die C-Laufzeit der Engine wieder zerlegt (Backslashes vor Anführungszeichen verdoppelt).
std::string quote_argument(const std::string& argument);

// Kommandozeile für nfsu.exe ohne den Exe-Namen: -data und alle gesetzten Schalter. display: zusätzlich Anzeige,
// Intro und abgeschalteter Verkehr als Schalter (nötig bei -background, -shot und -quit, dann liest die Engine
// nfsu.ini nicht).
std::string engine_arguments(const std::string& game_dir, const SwitchValues& values,
                             const Settings* display = nullptr);

// Fenstergröße aus zwei Feldern: beide leer (oder "0") = automatisch, sonst mindestens 320x240. false: ungültig.
bool parse_window_size(const std::string& width, const std::string& height, DisplaySettings& out);

// launcher.ini neben dem Launcher: was nicht in nfsu.ini gehört.
struct LauncherConfig {
    std::string game_dir;              // leer: Vorgabe (engine/config/game_folder.h)
    bool display_as_switches = false;  // Anzeige auch als Schalter anhängen
    SwitchValues switches;             // one_time_switches() are left out when saving and loading
};

// Zeilen "schlüssel = wert", # am Zeilenanfang ist ein Kommentar (Pfade dürfen # und ; enthalten).
LauncherConfig parse_launcher_config(const std::string& text);
std::string format_launcher_config(const LauncherConfig& config);
bool load_launcher_config(const std::string& path, LauncherConfig& config);
bool save_launcher_config(const std::string& path, const LauncherConfig& config);

}  // namespace nfsu::launcher
