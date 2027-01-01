// re-nfsu-setup.exe: installiert re-nfsu für Spieler ohne Build-Umgebung (docs/installer.md).
//   re-nfsu-setup.exe                          Fenster: Spielordner wählen, "Install", "Uninstall"
//   re-nfsu-setup.exe /S /game <ordner> [/desktop] [/force]   still installieren
//   re-nfsu-setup.exe /S /uninstall            still deinstallieren
// Exitcodes (re-playbook HANDBUCH.md Abschnitt 12): 0 ok, 1 Fehler, 3 keine Spieldaten im Ordner. 2 (unbekannte
// Fassung) kommt nicht vor, weil keine Fassung geprüft wird; /force wird angenommen und hat keine Wirkung.
// Testschalter: /testroot <ordner> (nichts davon in Startmenü, Desktop oder Apps), dazu für das Fenster
// -background, -shot <png> und -quit. Protokoll immer in %TEMP%\re-nfsu-setup.log.
// Aufbau nach re-sacredgold setup/setup.cpp (eigener Code desselben Autors).
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

#include <cstdio>
#include <string>

#include "config/game_folder.h"
#include "core/background.h"
#include "core/wide_text_win32.h"
#include "installer.h"
#include "nfsu_version.h"
#include "resource.h"
#include "winui/dialog.h"
#include "winui/game_status.h"
#include "winui/text.h"

namespace nfsu::setup {
namespace {

const wchar_t kTitle[] = L"re-nfsu Setup";

struct Args {
    bool quiet = false, uninstall = false, desktop = false;
    std::wstring game, test_root;
    winui::TestSwitches test;
};

Layout g_layout;
bool g_uninstalled = false;

void note(const std::wstring& line) {
    wchar_t tmp[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) return;
    FILE* f = _wfopen((std::wstring(tmp) + L"re-nfsu-setup.log").c_str(), L"a, ccs=UTF-8");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fwprintf(f, L"%04u-%02u-%02u %02u:%02u:%02u %ls\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond,
             line.c_str());
    fclose(f);
}

// Prüfung und Text wie im Launcher (winui/game_status.h).
bool check_folder(const std::wstring& dir, std::wstring& message) {
    return winui::describe_game_folder(dir, message);
}

// Meldungen nur ohne Hintergrundmodus, immer ins Protokoll.
int tell(HWND owner, const std::wstring& text, UINT flags, int unattended) {
    note(text);
    if (background_mode()) return unattended;
    return MessageBoxW(owner, text.c_str(), kTitle, flags);
}

bool do_install(const std::wstring& game, bool desktop, std::wstring& error) {
    note(L"Installing to " + g_layout.install_dir + L", game " + game);
    if (install(g_layout, game, desktop, error)) {
        note(L"Installed");
        return true;
    }
    note(L"Error: " + error);
    return false;
}

bool do_uninstall(std::wstring& error) {
    note(L"Uninstalling from " + g_layout.install_dir);
    if (uninstall(g_layout, error)) {
        g_uninstalled = true;
        note(L"Uninstalled");
        return true;
    }
    note(L"Error: " + error);
    return false;
}

std::wstring dialog_game(HWND dlg) {
    return winui::trimmed(winui::item_text(dlg, IDC_GAME));
}

void refresh(HWND dlg) {
    std::wstring status;
    const bool ok = check_folder(dialog_game(dlg), status);
    if (ok) status += L" Ready to install.";
    SetDlgItemTextW(dlg, IDC_STATUS, status.c_str());
    EnableWindow(GetDlgItem(dlg, IDOK), ok);
    EnableWindow(GetDlgItem(dlg, IDC_UNINSTALL), is_installed(g_layout));
}

void on_install(HWND dlg) {
    const std::wstring game = dialog_game(dlg);
    std::wstring problem;
    if (!check_folder(game, problem)) return;
    std::wstring error;
    if (!do_install(game, IsDlgButtonChecked(dlg, IDC_DESKTOP) == BST_CHECKED, error)) {
        tell(dlg, error, MB_OK | MB_ICONERROR, IDOK);
        return;
    }
    refresh(dlg);
    const std::wstring done = L"re-nfsu " + wide_from_utf8(NFSU_VERSION) +
                              L" is installed. Start it from the Start menu (re-nfsu).\n\nOpen the launcher now?";
    if (tell(dlg, done, MB_YESNO | MB_ICONINFORMATION, IDNO) == IDYES) {
        ShellExecuteW(dlg, nullptr, launcher_path(g_layout).c_str(), nullptr, g_layout.install_dir.c_str(),
                      SW_SHOWNORMAL);
        DestroyWindow(dlg);
    }
}

void on_uninstall(HWND dlg) {
    const std::wstring question = L"Remove re-nfsu? Your settings and career save in " + g_layout.install_dir +
                                  L" are kept.\n\nThe original game is not touched.";
    if (tell(dlg, question, MB_YESNO | MB_ICONQUESTION, IDNO) != IDYES) return;
    std::wstring error;
    if (!do_uninstall(error)) {
        tell(dlg, error, MB_OK | MB_ICONERROR, IDOK);
        return;
    }
    tell(dlg, L"re-nfsu has been removed.", MB_OK | MB_ICONINFORMATION, IDOK);
    if (dlg) DestroyWindow(dlg);
}

std::wstring g_game;  // Vorgabe aus /game

INT_PTR CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM) {
    // NOLINTNEXTLINE(bugprone-switch-missing-default-case): Nachrichten und IDs, der Rest fällt bewusst durch
    switch (msg) {
        case WM_INITDIALOG: {
            SetWindowTextW(dlg, (std::wstring(kTitle) + L" " + wide_from_utf8(NFSU_VERSION)).c_str());
            winui::set_own_icon(dlg);
            // Apps-Eintrag einer früheren Installation, sonst Eintrag von EA, sonst "Durchsuchen".
            const std::wstring game = g_game.empty() ? wide_from_utf8(find_game_folder()) : g_game;
            SetDlgItemTextW(dlg, IDC_GAME, game.c_str());
            SetDlgItemTextW(dlg, IDC_TARGET,
                            (L"Installs for you only, without admin rights, to " + g_layout.install_dir).c_str());
            CheckDlgButton(dlg, IDC_DESKTOP, BST_CHECKED);
            refresh(dlg);
            return background_mode() ? FALSE : TRUE;
        }
        case WM_COMMAND:
            // NOLINTNEXTLINE(bugprone-switch-missing-default-case): Nachrichten und IDs, der Rest fällt bewusst durch
            switch (LOWORD(wp)) {
                case IDC_GAME:
                    if (HIWORD(wp) == EN_CHANGE) refresh(dlg);
                    return TRUE;
                case IDC_BROWSE: {
                    std::wstring path;
                    if (winui::browse_folder(dlg, L"Choose the Need for Speed Underground folder", path))
                        SetDlgItemTextW(dlg, IDC_GAME, path.c_str());
                    return TRUE;
                }
                case IDOK:
                    on_install(dlg);
                    return TRUE;
                case IDC_UNINSTALL:
                    on_uninstall(dlg);
                    return TRUE;
                case IDCANCEL:
                    DestroyWindow(dlg);
                    return TRUE;
            }
            break;
    }
    return FALSE;
}

Args parse_args() {
    Args a;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        if (winui::take_test_switch(argc, argv, i, a.test)) continue;
        const wchar_t* s = argv[i];
        const bool more = i + 1 < argc;
        if (lstrcmpiW(s, L"/S") == 0)
            a.quiet = true;
        else if (lstrcmpiW(s, L"/uninstall") == 0)
            a.uninstall = true;
        else if (lstrcmpiW(s, L"/desktop") == 0)
            a.desktop = true;
        else if (lstrcmpiW(s, L"/game") == 0 && more)
            a.game = winui::trimmed(argv[++i]);
        else if (lstrcmpiW(s, L"/testroot") == 0 && more)
            a.test_root = winui::trimmed(argv[++i]);
    }
    // NOLINTNEXTLINE(bugprone-multi-level-implicit-pointer-conversion): LocalFree nimmt das Feld als HLOCAL
    LocalFree(argv);
    return a;
}

int run_quiet(const Args& args) {
    std::wstring error;
    if (args.uninstall) return do_uninstall(error) ? 0 : 1;
    std::wstring problem;
    if (!check_folder(args.game, problem)) {
        note(L"Checked " + args.game + L": " + problem);
        return 3;
    }
    return do_install(args.game, args.desktop, error) ? 0 : 1;
}

int run() {
    const Args args = parse_args();
    g_layout = args.test_root.empty() ? user_layout() : test_layout(args.test_root);
    g_game = args.game;
    note(L"re-nfsu-setup " + wide_from_utf8(NFSU_VERSION) + L" started");
    int code = 0;
    if (args.quiet)
        code = run_quiet(args);
    else if (args.uninstall)
        on_uninstall(nullptr);  // Knopf "Uninstall" der Windows-Einstellungen
    else
        code = winui::run_dialog(IDD_SETUP, dialog_proc, args.test);
    note(L"Done, exit code " + std::to_wstring(code));
    if (g_uninstalled) remove_own_copy(g_layout);  // erst hier, nach allen Meldungsfenstern
    return code;
}

}  // namespace
}  // namespace nfsu::setup

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    CoInitialize(nullptr);
    const int code = nfsu::setup::run();
    CoUninitialize();
    return code;
}
