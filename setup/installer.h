#pragma once
// Installieren und Deinstallieren pro Benutzer, ohne Fenster (docs/installer.md). Übernommen und angepasst aus
// re-sacredgold setup/setup.cpp und re-silver setup/setup.cpp (eigener Code desselben Autors).
#include <string>

namespace nfsu::setup {

// Alle Orte, die das Setup anfasst.
struct Layout {
    std::wstring install_dir;
    std::wstring start_menu_dir;  // Ordner im Startmenü
    std::wstring desktop_dir;
    std::wstring apps_key;        // unter HKEY_CURRENT_USER
    std::wstring uninstall_args;  // hängt an UninstallString (Testlauf: derselbe Testordner)
};

// %LOCALAPPDATA%\Programs\re-nfsu, Startmenü und Desktop des Benutzers, Apps-Eintrag.
Layout user_layout();
// Für Testläufe: Programm, Startmenü und Desktop liegen unter root, der Eintrag unter HKCU\Software\re-nfsu-test.
// Nichts davon taucht in Startmenü, Desktop oder Apps des Benutzers auf.
Layout test_layout(const std::wstring& root);

std::wstring engine_path(const Layout& layout);
std::wstring launcher_path(const Layout& layout);

// Ordner der letzten Installation aus dem Apps-Eintrag bzw. der Spielordner darin.
bool is_installed(const Layout& layout);

// Schreibt nfsu.exe, re-nfsu-launcher.exe und eine Kopie des Setups, Verknüpfungen und Apps-Eintrag.
// game_dir wird nur gemerkt, nie verändert. false mit Meldung in error.
bool install(const Layout& layout, const std::wstring& game_dir, bool desktop, std::wstring& error);

// Entfernt Programme, Logs, Verknüpfungen und Apps-Eintrag. nfsu.ini, launcher.ini und der Spielstand bleiben,
// dann bleibt auch der Ordner.
bool uninstall(const Layout& layout, std::wstring& error);

// Läuft das Setup selbst aus dem Installationsordner, kann es seine Datei erst nach dem Ende löschen. Deshalb nach
// einem Deinstallieren als Letztes vor dem Beenden aufrufen (nach allen Meldungsfenstern).
void remove_own_copy(const Layout& layout);

}  // namespace nfsu::setup
