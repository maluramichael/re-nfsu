#pragma once
// Gemeinsames Fensterwerk von Launcher und Setup: Dialog zeigen und Nachrichtenschleife, Testschalter -background,
// -shot <png> und -quit, eigenes Icon, Ordnerwahl. Hintergrundmodus nach re-playbook HANDBUCH.md Abschnitt 18:
// Fenster ohne Aktivierung hinter allen anderen, WM_INITDIALOG gibt FALSE zurück, keine MessageBox.
// Aufnahme per PrintWindow und Ordnerwahl übernommen aus re-sacredgold launcher/main.cpp und setup/setup.cpp.
#include <windows.h>

#include <string>

namespace nfsu::winui {

struct TestSwitches {
    std::wstring shot;  // -shot <png>: Fensterinhalt speichern
    bool quit = false;  // -quit: danach schließen
};

// Nimmt -background, -shot <png> und -quit an argv[i] (i rückt über den Wert). false: anderer Schalter.
// Alle drei schalten den Hintergrundmodus ein (core/background.h), die Engine erbt ihn beim Start.
bool take_test_switch(int argc, wchar_t** argv, int& i, TestSwitches& out);

// Legt den Dialog unsichtbar an, zeigt ihn (im Hintergrundmodus ganz hinten, ohne Aktivierung) und läuft, bis er
// zerstört ist (DestroyWindow, nicht EndDialog). Rückgabe: 0, oder 1 wenn Dialog oder Aufnahme scheitern.
int run_dialog(int resource_id, DLGPROC proc, const TestSwitches& test);

// Eigenes Icon (Ressource 1) in Titelleiste und Taskleiste.
void set_own_icon(HWND dlg);

// Ordnerwahl. false: abgebrochen.
bool browse_folder(HWND owner, const wchar_t* title, std::wstring& path);

}  // namespace nfsu::winui
