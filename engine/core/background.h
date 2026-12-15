#pragma once
// Hintergrundmodus für Testläufe, während am selben Rechner gearbeitet wird (re-playbook HANDBUCH.md
// Abschnitt 18, Vorlage templates/engine/background.h aus re-sacredgold engine/core/background.h).
//
// Ein: Umgebungsvariable NFSU_BACKGROUND=1 (jeder Wert außer leer und "0") oder Option -background. -shot und
// -quit schalten ihn auch ein. set_background_mode() setzt die Variable im Prozess, damit Kindprozesse sie erben.
//
// Wirkung:
// - Fenster außerhalb aller Bildschirme (re::kBackgroundPos), ohne Aktivierung, auch nach Moduswechseln; D3D9 zeichnet
//   in den Bildpuffer, -shot liest ihn (platform/window.cpp, winui/dialog.cpp).
// - Kein Vollbild, Alt+Enter wirkungslos, Maus nie einfangen (app/display.cpp).
// - Kein Ton, keine MessageBox (Fehler ins Log und Exitcode 1), nfsu.ini weder lesen noch schreiben (app/).
#include <cstdlib>

#include "platform/os.h"

#include "re/background.h"

namespace nfsu {

inline bool background_mode() {
    return re::background_mode("NFSU_BACKGROUND");
}

inline void set_background_mode() {
#ifdef _WIN32
    SetEnvironmentVariableA("NFSU_BACKGROUND", "1");  // für Kindprozesse (CreateProcess erbt die Win32-Umgebung)
    _putenv_s("NFSU_BACKGROUND", "1");                // für getenv in diesem Prozess
#else
    setenv("NFSU_BACKGROUND", "1", 1);  // für Kindprozesse und getenv in diesem Prozess
#endif
}

}  // namespace nfsu
