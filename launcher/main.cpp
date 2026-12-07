// re-nfsu-launcher.exe: Einstellungen und Startschalter von nfsu.exe (docs/launcher.md). Liegt neben nfsu.exe.
//   re-nfsu-launcher.exe [-data <spielordner>] [-config <ordner>] [-tab 0..4] [-save] [-play]
//                        [-background] [-shot <bild.png>] [-quit]
// Liest und schreibt nfsu.ini (engine/config/settings, dieselbe Datei wie das Spiel) und launcher.ini.
// Testschalter: -tab wählt den Reiter, -save drückt "Save", -play drückt "Play", -config legt beide ini in
// einen anderen Ordner. Im Hintergrundmodus (-background, -shot, -quit, NFSU_BACKGROUND) öffnet sich das Fenster
// ohne Fokus ganz hinten, es gibt keine MessageBox, und ohne -config wird nichts gespeichert.
// Aufbau nach re-sacredgold launcher/main.cpp (eigener Code desselben Autors).
#include <windows.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <uxtheme.h>

#include <cstdio>
#include <string>

#include "config/game_folder.h"
#include "controls.h"
#include "core/background.h"
#include "core/file.h"
#include "core/log.h"
#include "option_page.h"
#include "resource.h"
#include "winui/dialog.h"
#include "winui/game_status.h"
#include "winui/text.h"

namespace nfsu::launcher {
namespace {

constexpr int kPageCount = 5;
constexpr UINT_PTR kGameCheckTimer = 1;
constexpr UINT kRefresh = WM_APP + 1;    // Anzeige der Schalter nachziehen, nachdem das Feld seinen Wert hat
constexpr UINT kAutomatic = WM_APP + 2;  // -save und -play
const wchar_t kTitle[] = L"re-nfsu Launcher";

struct Args {
    std::wstring data, config_dir;
    int tab = 0;
    bool save = false, play = false;
    winui::TestSwitches test;
};

struct State {
    Args args;
    std::string exe_dir, config_dir;
    LauncherConfig config;
    Settings settings;
    HWND dialog = nullptr;
    HWND pages[kPageCount] = {};
    std::string game_dir;  // zuletzt geprüfter Spielordner
    bool game_ok = false;
    bool failed = false;
};
State g;

HWND game_page() {
    return g.pages[0];
}
HWND video_page() {
    return g.pages[1];
}
HWND dev_page() {
    return g.pages[2];
}

std::string ini_path() {
    return path_join(g.config_dir, "nfsu.ini");
}
std::string config_path() {
    return path_join(g.config_dir, "launcher.ini");
}
std::string engine_path() {
    return path_join(g.exe_dir, "nfsu.exe");
}

void show_message(const wchar_t* text) {
    SetDlgItemTextW(g.dialog, IDC_MESSAGE, text);
}

void show_error(const std::wstring& text) {
    std::string utf8(size_t(WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), -1, &utf8[0], int(utf8.size()), nullptr, nullptr);
    log_line("Launcher: %s", utf8.c_str());
    if (background_mode()) {
        g.failed = true;  // keine MessageBox: sie nähme den Fokus
        show_message(text.c_str());
    } else {
        MessageBoxW(g.dialog, text.c_str(), kTitle, MB_OK | MB_ICONERROR);
    }
}

std::wstring game_field() {
    return winui::trimmed(winui::item_text(game_page(), IDC_GAME));
}

void check_game() {
    std::string ansi;
    std::wstring status;
    g.game_ok = winui::describe_game_folder(game_field(), ansi, status);
    SetDlgItemTextW(game_page(), IDC_GAME_STATUS, status.c_str());
    EnableWindow(GetDlgItem(g.dialog, IDOK), g.game_ok && file_exists(engine_path()));
    if (ansi != g.game_dir) {
        g.game_dir = ansi;
        fill_game_lists(dev_page(), g.game_ok ? ansi : std::string());
    }
}

// Kommandozeile, wie "Play" sie jetzt bauen würde.
std::string current_arguments(const Settings& settings) {
    const bool as_switches = IsDlgButtonChecked(dev_page(), IDC_AS_SWITCHES) == BST_CHECKED;
    return engine_arguments(g.game_dir, read_switches(dev_page()), as_switches ? &settings : nullptr);
}

void refresh_preview() {
    Settings s = g.settings;
    read_settings(game_page(), video_page(), s);
    SetDlgItemTextW(dev_page(), IDC_CMDLINE, (L"nfsu.exe " + winui::widen(current_arguments(s))).c_str());
    // Gespeicherte Entwicklerschalter wirken beim Start mit, auch wenn man sie auf diesem Reiter nicht sieht.
    const SwitchValues values = read_switches(dev_page());
    std::wstring extra;
    if (!values.empty()) {
        extra = L"Note: these switches from the Developer tab are added at start:";
        for (const auto& kv : values) extra += L" -" + winui::widen(kv.first);
    }
    SetDlgItemTextW(game_page(), IDC_EXTRA, extra.c_str());
}

// Liest alle Felder. false mit Meldung, wenn ein Wert nicht geht.
bool read_form() {
    if (!read_settings(game_page(), video_page(), g.settings)) {
        show_error(L"Window size: leave both fields empty or enter at least 320 x 240.");
        return false;
    }
    const std::wstring bad = read_options(g.pages[3], g.pages[4], g.settings.options);
    if (!bad.empty()) {
        show_error(bad);
        return false;
    }
    g.config.switches = read_switches(dev_page());
    g.config.display_as_switches = IsDlgButtonChecked(dev_page(), IDC_AS_SWITCHES) == BST_CHECKED;
    const std::string error = check_switches(g.config.switches);
    if (!error.empty()) {
        show_error(winui::from_utf8(error));
        return false;
    }
    return true;
}

bool save() {
    if (!read_form()) return false;
    if (background_mode() && g.args.config_dir.empty()) {
        log_line("Launcher: Hintergrundmodus ohne -config, nichts gespeichert");
        return true;
    }
    // Den Ordner nur merken, wenn er von der Vorgabe abweicht (sonst folgt der Launcher einem neuen Setup).
    g.config.game_dir = g.game_dir == find_game_folder() ? std::string() : g.game_dir;
    if (!save_settings(ini_path(), g.settings) || !save_launcher_config(config_path(), g.config)) {
        show_error(L"Could not save to " + winui::widen(g.config_dir) + L".");
        return false;
    }
    show_message(L"Saved.");
    return true;
}

void play() {
    KillTimer(g.dialog, kGameCheckTimer);
    check_game();
    if (!g.game_ok) {
        show_error(L"The game folder is incomplete.");
        return;
    }
    const std::string exe = engine_path();
    if (!file_exists(exe)) {
        show_error(L"nfsu.exe is not next to the launcher. Please reinstall re-nfsu.");
        return;
    }
    if (!save()) return;
    const std::string command = quote_argument(exe) + " " + current_arguments(g.settings);
    log_line("Launcher: %s", command.c_str());
    STARTUPINFOA si = {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    std::string line = command;  // CreateProcessA darf den Puffer ändern
    // Im Hintergrundmodus erbt die Engine NFSU_BACKGROUND und legt ihr Fenster selbst nach hinten.
    if (!CreateProcessA(exe.c_str(), &line[0], nullptr, nullptr, FALSE, 0, nullptr, g.exe_dir.c_str(), &si, &pi)) {
        show_error(L"Could not start nfsu.exe (error " + std::to_wstring(GetLastError()) + L").");
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    DestroyWindow(g.dialog);
}

void show_page(int index) {
    for (int i = 0; i < kPageCount; ++i) ShowWindow(g.pages[i], i == index ? SW_SHOWNA : SW_HIDE);
}

INT_PTR CALLBACK page_proc(HWND page, UINT msg, WPARAM wp, LPARAM lp) {
    // NOLINTNEXTLINE(bugprone-switch-missing-default-case): Nachrichten und IDs, der Rest fällt bewusst durch
    switch (msg) {
        case WM_INITDIALOG:
            return FALSE;  // kein Fokus (Hintergrundmodus)
        case WM_COMMAND:
            SendMessageW(GetParent(page), WM_COMMAND, wp, lp);
            return TRUE;
    }
    return FALSE;
}

void create_pages(HWND dlg) {
    HWND tabs = GetDlgItem(dlg, IDC_TABS);
    const wchar_t* const titles[kPageCount] = {L"Game", L"Graphics", L"Developer", L"Sound and game", L"Controls"};
    for (int i = 0; i < kPageCount; ++i) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(titles[i]);
        SendMessageW(tabs, TCM_INSERTITEMW, WPARAM(i), LPARAM(&item));
    }
    RECT area;
    GetWindowRect(tabs, &area);
    MapWindowPoints(nullptr, dlg, reinterpret_cast<POINT*>(&area), 2);
    SendMessageW(tabs, TCM_ADJUSTRECT, FALSE, LPARAM(&area));
    const int ids[kPageCount] = {IDD_PAGE_GAME, IDD_PAGE_VIDEO, IDD_PAGE_DEV, IDD_PAGE_OPTIONS, IDD_PAGE_OPTIONS};
    for (int i = 0; i < kPageCount; ++i) {
        g.pages[i] = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(ids[i]), dlg, page_proc, 0);
        EnableThemeDialogTexture(g.pages[i], ETDT_ENABLETAB);
        // Über dem Reiter-Steuerelement und in der Tab-Reihenfolge direkt dahinter.
        SetWindowPos(g.pages[i], HWND_TOP, area.left, area.top, area.right - area.left, area.bottom - area.top,
                     SWP_NOACTIVATE);
    }
}

void init(HWND dlg) {
    g.dialog = dlg;
    SetWindowTextW(dlg, (std::wstring(kTitle) + L" " + winui::widen(NFSU_VERSION)).c_str());
    winui::set_own_icon(dlg);
    create_pages(dlg);
    if (!setup_controls(game_page(), video_page(), dev_page())) g.failed = true;
    show_settings(game_page(), video_page(), g.settings);
    create_option_fields(g.pages[3], g.pages[4]);
    show_options(g.pages[3], g.pages[4], g.settings.options);
    show_switches(dev_page(), g.config.switches);
    CheckDlgButton(dev_page(), IDC_AS_SWITCHES, g.config.display_as_switches ? BST_CHECKED : BST_UNCHECKED);
    const std::wstring dir =
        g.args.data.empty() ? winui::widen(find_game_folder(g.config.game_dir)) : winui::trimmed(g.args.data);
    SetDlgItemTextW(game_page(), IDC_GAME, dir.c_str());
    KillTimer(dlg, kGameCheckTimer);
    check_game();
    const int tab = g.args.tab >= 0 && g.args.tab < kPageCount ? g.args.tab : 0;
    SendDlgItemMessageW(dlg, IDC_TABS, TCM_SETCURSEL, WPARAM(tab), 0);
    show_page(tab);
    refresh_preview();
    if (g.args.save || g.args.play) PostMessageW(dlg, kAutomatic, 0, 0);
}

INT_PTR CALLBACK dialog_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
    // NOLINTNEXTLINE(bugprone-switch-missing-default-case): Nachrichten und IDs, der Rest fällt bewusst durch
    switch (msg) {
        case WM_INITDIALOG:
            init(dlg);
            return background_mode() ? FALSE : TRUE;  // TRUE ließe den Dialog-Manager ein Feld fokussieren
        case WM_NOTIFY: {
            const NMHDR* nm = reinterpret_cast<const NMHDR*>(lp);
            if (nm->idFrom == IDC_TABS && nm->code == TCN_SELCHANGE)
                show_page(int(SendMessageW(nm->hwndFrom, TCM_GETCURSEL, 0, 0)));
            return FALSE;
        }
        case WM_TIMER:
            if (wp != kGameCheckTimer) return FALSE;
            KillTimer(dlg, kGameCheckTimer);
            check_game();
            refresh_preview();
            return TRUE;
        case kRefresh:
            if (dev_page()) refresh_preview();
            return TRUE;
        case kAutomatic:
            if (g.args.play)
                play();
            else
                save();
            return TRUE;
        case WM_COMMAND: {
            const int id = LOWORD(wp), code = HIWORD(wp);
            // NOLINTNEXTLINE(bugprone-switch-missing-default-case): Nachrichten und IDs, der Rest fällt bewusst durch
            switch (id) {
                case IDOK:
                    play();
                    return TRUE;
                case IDC_SAVE:
                    save();
                    return TRUE;
                case IDCANCEL:
                    DestroyWindow(dlg);
                    return TRUE;
                case IDC_BROWSE: {
                    std::wstring path;
                    if (winui::browse_folder(dlg, L"Choose the Need for Speed Underground folder", path))
                        SetDlgItemTextW(game_page(), IDC_GAME, path.c_str());
                    return TRUE;
                }
            }
            if (!dev_page() || id == IDC_CMDLINE) return TRUE;
            if (id == IDC_GAME && code == EN_CHANGE) SetTimer(dlg, kGameCheckTimer, 400, nullptr);
            if (id == IDC_WINDOW && code == CBN_SELCHANGE) update_fullscreen_choice(video_page());
            if (code == EN_CHANGE || code == CBN_SELCHANGE || code == CBN_EDITCHANGE || code == BN_CLICKED) {
                show_message(L"");
                PostMessageW(dlg, kRefresh, 0, 0);
            }
            return TRUE;
        }
    }
    return FALSE;
}

Args parse_args() {
    Args a;
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i < argc; ++i) {
        const std::wstring s = argv[i];
        const bool more = i + 1 < argc;
        if (winui::take_test_switch(argc, argv, i, a.test)) continue;
        if (s == L"-data" && more)
            a.data = argv[++i];
        else if (s == L"-config" && more)
            a.config_dir = argv[++i];
        else if (s == L"-tab" && more)
            a.tab = _wtoi(argv[++i]);
        else if (s == L"-save")
            a.save = true;
        else if (s == L"-play")
            a.play = true;
    }
    // NOLINTNEXTLINE(bugprone-multi-level-implicit-pointer-conversion): LocalFree nimmt das Feld als HLOCAL
    LocalFree(argv);
    return a;
}

int run() {
    g.args = parse_args();
    g.exe_dir = exe_directory();
    g.config_dir = g.exe_dir;
    if (!g.args.config_dir.empty()) winui::to_ansi(g.args.config_dir, g.config_dir);
    log_open(path_join(g.config_dir, "launcher.log"));
    load_settings(ini_path(), g.settings);
    load_launcher_config(config_path(), g.config);
    const int shown = winui::run_dialog(IDD_LAUNCHER, dialog_proc, g.args.test);
    return shown != 0 || g.failed ? 1 : 0;
}

}  // namespace
}  // namespace nfsu::launcher

int WINAPI wWinMain(HINSTANCE, HINSTANCE, LPWSTR, int) {
    CoInitialize(nullptr);
    INITCOMMONCONTROLSEX icc = {sizeof(icc), ICC_TAB_CLASSES | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&icc);
    const int code = nfsu::launcher::run();
    CoUninitialize();
    return code;
}
