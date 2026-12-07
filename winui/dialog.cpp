#include "winui/dialog.h"

#include <commctrl.h>
#include <objbase.h>
#include <shlobj.h>

#include <cstdint>
#include <vector>

#include "core/background.h"
#include "core/log.h"
#include "validation/png.h"
#include "winui/text.h"

namespace nfsu::winui {
namespace {

constexpr UINT_PTR kShotTimer = 0x5107;
TestSwitches g_test;
bool g_failed = false;

// Client-Bereich per PrintWindow als PNG, unabhängig davon, ob das Fenster verdeckt ist.
bool save_window_png(HWND hwnd, const std::string& path) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right, h = rc.bottom;
    if (w <= 0 || h <= 0) return false;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;  // Zeilen von oben
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!bmp || !bits) {
        DeleteDC(mem);
        return false;
    }
    HGDIOBJ old = SelectObject(mem, bmp);
    const BOOL printed = PrintWindow(hwnd, mem, PW_CLIENTONLY);
    GdiFlush();
    std::vector<uint8_t> rgb(size_t(w) * size_t(h) * 3);
    const uint8_t* bgra = static_cast<const uint8_t*>(bits);
    for (size_t i = 0; i < size_t(w) * size_t(h); ++i) {
        rgb[i * 3 + 0] = bgra[i * 4 + 2];
        rgb[i * 3 + 1] = bgra[i * 4 + 1];
        rgb[i * 3 + 2] = bgra[i * 4 + 0];
    }
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    return printed && validation::write_png(path, uint32_t(w), uint32_t(h), rgb);
}

void CALLBACK shot_timer(HWND dlg, UINT, UINT_PTR id, DWORD) {
    KillTimer(dlg, id);
    if (!g_test.shot.empty()) {
        std::string path;
        if (!to_ansi(g_test.shot, path) || !save_window_png(dlg, path)) {
            log_line("Bild nicht gespeichert");
            g_failed = true;
        }
    }
    if (g_test.quit) DestroyWindow(dlg);
}

}  // namespace

bool take_test_switch(int argc, wchar_t** argv, int& i, TestSwitches& out) {
    const std::wstring a = argv[i];
    if (a == L"-background") {
    } else if (a == L"-shot" && i + 1 < argc) {
        out.shot = argv[++i];
    } else if (a == L"-quit") {
        out.quit = true;
    } else {
        return false;
    }
    set_background_mode();
    return true;
}

int run_dialog(int resource_id, DLGPROC proc, const TestSwitches& test) {
    g_test = test;
    g_failed = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    HWND dlg = CreateDialogParamW(inst, MAKEINTRESOURCEW(resource_id), nullptr, proc, 0);
    if (!dlg) {
        log_line("Dialog %d nicht angelegt (Fehler %lu)", resource_id, GetLastError());
        return 1;
    }
    if (background_mode()) {
        // Nicht ShowWindow: Windows ersetzt das erste durch die Startangabe des Aufrufers (HANDBUCH.md Abschnitt 18).
        SetWindowPos(dlg, HWND_BOTTOM, re::kBackgroundPos, re::kBackgroundPos, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    } else {
        ShowWindow(dlg, SW_SHOWNORMAL);
    }
    UpdateWindow(dlg);
    if (!test.shot.empty() || test.quit) SetTimer(dlg, kShotTimer, 700, shot_timer);
    MSG m;
    while (IsWindow(dlg) && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(dlg, &m)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
    return g_failed ? 1 : 0;
}

void set_own_icon(HWND dlg) {
    HINSTANCE inst = GetModuleHandleW(nullptr);
    for (const int big : {0, 1}) {
        HANDLE icon = LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(big ? SM_CXICON : SM_CXSMICON),
                                 GetSystemMetrics(big ? SM_CYICON : SM_CYSMICON), LR_SHARED);
        if (icon) SendMessageW(dlg, WM_SETICON, big ? ICON_BIG : ICON_SMALL, LPARAM(icon));
    }
}

bool browse_folder(HWND owner, const wchar_t* title, std::wstring& path) {
    BROWSEINFOW bi = {};
    bi.hwndOwner = owner;
    bi.lpszTitle = title;
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return false;
    wchar_t buf[MAX_PATH] = {};
    const bool ok = SHGetPathFromIDListW(pidl, buf) != FALSE;
    CoTaskMemFree(pidl);
    if (ok) path = buf;
    return ok;
}

}  // namespace nfsu::winui
