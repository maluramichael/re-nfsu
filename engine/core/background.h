#pragma once
// Hintergrundmodus für Testläufe, während der Autor am Rechner arbeitet oder spielt (re-playbook HANDBUCH.md
// Abschnitt 18, Vorlage templates/engine/background.h aus re-sacredgold engine/core/background.h).
//
// Ein: Umgebungsvariable NFSU_BACKGROUND=1 (jeder Wert außer leer und "0") oder Option -background. -shot und
// -quit schalten ihn auch ein. set_background_mode() setzt die Variable im Prozess, damit Kindprozesse sie erben.
//
// Wirkung:
// - Fenster ohne Aktivierung ganz hinten (SW_SHOWNOACTIVATE, SetWindowPos HWND_BOTTOM, SWP_NOACTIVATE), nicht
//   minimiert: D3D9 lässt bei 0x0-Zeichenfläche Bilder aus, -shot bekäme nichts (platform/window.cpp).
// - Kein Vollbild, Alt+Enter wirkungslos, Maus nie einfangen (app/display.cpp).
// - Kein Ton, keine MessageBox (Fehler ins Log und Exitcode 1), nfsu.ini weder lesen noch schreiben (app/).
#include <windows.h>

#include <cstdlib>
#include <cstring>

namespace nfsu {

inline bool background_mode() {
    const char* v = std::getenv("NFSU_BACKGROUND");
    return v && *v && std::strcmp(v, "0") != 0;
}

inline void set_background_mode() {
    SetEnvironmentVariableA("NFSU_BACKGROUND", "1");  // für Kindprozesse (CreateProcess erbt die Win32-Umgebung)
    _putenv_s("NFSU_BACKGROUND", "1");                // für getenv in diesem Prozess
}

}  // namespace nfsu
