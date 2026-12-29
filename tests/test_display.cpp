// Anzeige und Steuerung automatisch und unsichtbar (re-playbook HANDBUCH.md Abschnitt 22, Gerüst
// templates/tests/test_display.cpp). Vorgabe vom 05.12.2026: "Jedes Spiel macht seine Grafik- und Steuerungstests
// selbst und unsichtbar." Fenster unsichtbar, Eingaben per SendMessage/PostMessage an genau dieses Fenster, nie
// ClipCursor und nie exklusives Vollbild, Bilder aus dem eigenen Bildpuffer, synthetischer Inhalt (keine Spieldaten).
//
// Pflichtfälle des Handbuchs, die NFSU nicht hat: Mausrad aus 7 und 8 (Kamera mit der Maus). Fall 2 (Maus
// zurückrechnen) steht in test_menu_mouse.cpp. Bewusst anders als 5: der Mausfang wird nicht erst
// durch einen Klick scharf, er gilt, solange ein Rennen läuft (Mode::captures_mouse); von Hand so geprüft.
#include "platform/os.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "core/background.h"
#include "core/file.h"
#include "gfx/border_fill.h"
#include "gfx/device.h"
#include "gfx/viewport.h"
#include "platform/window.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

void pump(Window& w) {
    for (int i = 0; i < 5; ++i) w.pump_messages();
}

// nicht "near": Makro aus windows.h
bool close_to(float a, float b) {
    return std::fabs(a - b) < 0.002f;
}

// Pixel des Bildpuffers als XRGB lesen (nach end_frame).
bool read_back(Device& d, std::vector<uint32_t>& out) {
    std::vector<uint8_t> bgra;
    if (!d.read_back_buffer(bgra)) return false;
    out.resize(bgra.size() / 4);
    std::memcpy(out.data(), bgra.data(), out.size() * 4);
    return true;
}

int brightness(uint32_t c) {
    return int((c >> 16) & 0xff) + int((c >> 8) & 0xff) + int(c & 0xff);
}

}  // namespace

// 1. Skalierung: Tabelle aus Abschnitt 5 (Spalte 640x480), 10-%-Regel und 25-%-Grenze.
NFSU_TEST(display_scale_table) {
    struct Case {
        int w, h;
        float want;
        const char* why;
    };
    const Case cases[] = {
        {800, 600, 1.0f, "roh 1,25: abrunden auf 1 (verliert 20 %, innerhalb der 25-%-Grenze)"},
        {1280, 720, 1.5f, "roh 1,5: abrunden verlöre 33 %, also gebrochen"},
        {1366, 768, 1.6f, "roh 1,6: gebrochen"},
        {1600, 900, 2.0f, "roh 1,875: aufrunden, 960 Zeilen ragen 6,7 % über 900"},
        {1920, 1080, 2.0f, "roh 2,25: abrunden auf 2"},
        {2000, 855, 1.78125f, "roh 1,78: aufrunden ragte 12 % über, abrunden verlöre 44 %, also gebrochen"},
        {2560, 1080, 2.0f, "roh 2,25: 2"},
        {2560, 1440, 3.0f, "roh 3: genau"},
        {3440, 1440, 3.0f, "roh 3: genau"},
        {3840, 2160, 4.0f, "roh 4,5: abrunden auf 4 (5 ragte 11 % über)"},
    };
    for (const Case& c : cases)
        check(close_to(ui_rect(c.w, c.h, true).h / 480.0f, c.want),
              std::to_string(c.w) + "x" + std::to_string(c.h) + ": " + c.why);
}

// 3. Fenster und randlos am unsichtbaren Fenster.
NFSU_TEST(display_window_modes) {
    set_background_mode();
    Window w("nfsu test modes", 640, 480, false);
    Device d(w.handle(), w.width(), w.height());
    HWND h = w.handle();
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoA(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    const int mw = mi.rcMonitor.right - mi.rcMonitor.left, mh = mi.rcMonitor.bottom - mi.rcMonitor.top;

    w.set_borderless();
    RECT wr;
    GetWindowRect(h, &wr);
    check(EqualRect(&wr, &mi.rcMonitor) != FALSE, "randlos: Lage gleich rcMonitor");
    check(w.width() == mw && w.height() == mh,
          "randlos: Zeichenfläche = Monitor " + std::to_string(mw) + "x" + std::to_string(mh));
    const LONG popup = GetWindowLongA(h, GWL_STYLE);
    check((popup & WS_POPUP) != 0 && (popup & WS_CAPTION) == 0, "randlos: WS_POPUP ohne WS_CAPTION");
    check(d.set_windowed(w.width(), w.height()) && d.width() == mw && d.height() == mh, "Bildpuffer folgt randlos");

    w.set_windowed(640, 480);
    check(w.width() == 640 && w.height() == 480, "zurück ins Fenster mit der alten Zeichenfläche 640x480");
    check((GetWindowLongA(h, GWL_STYLE) & WS_CAPTION) == WS_CAPTION, "Fenster wieder mit Rahmen (WS_CAPTION)");
    check(d.set_windowed(w.width(), w.height()) && d.width() == 640 && !d.exclusive(),
          "Bildpuffer zurück, nicht exklusiv");
    DisplayMode m;
    check(d.find_mode(mw, mh, m) && m.width > 0, "Moduswahl fürs exklusive Vollbild findet einen Modus (ohne Wechsel)");
}

// 4. Alt+Enter und 7. Eingaben.
NFSU_TEST(display_alt_enter_and_keys) {
    set_background_mode();
    Window w("nfsu test input", 320, 240, false);
    HWND h = w.handle();

    PostMessageA(h, WM_SYSKEYDOWN, VK_RETURN, 1 << 29);
    pump(w);
    check(w.take_fullscreen_toggle(), "Alt+Enter: einmal umschalten");
    check(!w.key_down(VK_RETURN), "Alt+Enter: Eingabetaste ist keine Taste (Menü bestätigte sonst)");
    check(!w.take_fullscreen_toggle(), "Umschalten nur einmal abholbar");
    PostMessageA(h, WM_SYSKEYDOWN, VK_RETURN, (1 << 29) | (1 << 30));
    pump(w);
    check(!w.take_fullscreen_toggle(), "gehaltenes Alt+Enter (Wiederholung) schaltet nicht nochmal");
    check(SendMessageA(h, WM_SYSCHAR, VK_RETURN, 1 << 29) == 0, "WM_SYSCHAR mit Enter verschluckt (kein Warnton)");
    PostMessageA(h, WM_KEYDOWN, VK_RETURN, 0);
    pump(w);
    check(w.key_down(VK_RETURN) && !w.take_fullscreen_toggle(), "Enter allein bleibt Taste und schaltet nicht um");
    PostMessageA(h, WM_KEYUP, VK_RETURN, 0);

    PostMessageA(h, WM_KEYDOWN, VK_UP, 0);
    PostMessageA(h, WM_KEYDOWN, 'C', 0);
    PostMessageA(h, WM_SYSKEYDOWN, VK_MENU, 1 << 29);
    pump(w);
    check(w.key_down(VK_UP) && w.key_down('C') && w.key_down(VK_MENU), "Tasten und Alt gedrückt");
    PostMessageA(h, WM_KEYUP, VK_UP, 0);
    pump(w);
    check(!w.key_down(VK_UP) && w.key_down('C'), "WM_KEYUP lässt nur diese Taste los");
    SendMessageA(h, WM_KILLFOCUS, 0, 0);
    check(!w.key_down('C') && !w.key_down(VK_MENU), "Fokusverlust (Alt-Tab) löscht alle Tasten, auch Alt");
}

// A slow frame finds several presses waiting. Each has to be seen down and up by whoever looks once per frame.
NFSU_TEST(display_short_presses_are_not_lost) {
    set_background_mode();
    Window w("nfsu test presses", 320, 240, false);
    pump(w);
    constexpr int kPresses = 3;
    for (int i = 0; i < kPresses; ++i) {
        PostMessageA(w.handle(), WM_SYSKEYDOWN, VK_F10, 1);
        PostMessageA(w.handle(), WM_SYSKEYUP, VK_F10, LPARAM(0xC0000001u));
    }
    for (int i = 0; i < kPresses; ++i) {
        w.pump_messages();
        check(w.key_down(VK_F10), "press " + std::to_string(i + 1) + " is seen down");
        w.pump_messages();
        check(!w.key_down(VK_F10), "press " + std::to_string(i + 1) + " is seen up");
    }
    w.pump_messages();
    check(!w.key_down(VK_F10), "no further press");
}

// 5. Mausfang als Entscheidung (im Test nie ClipCursor).
NFSU_TEST(display_mouse_capture_decision) {
    const bool want = true, bg = false, fg = true, min = false, move = false;
    check(Window::capture_decision(want, bg, fg, min, move), "Rennen läuft, Fenster vorn: einfangen");
    check(!Window::capture_decision(false, bg, fg, min, move), "Menü, Pause, Ergebnis (Modus will nicht): frei");
    check(!Window::capture_decision(want, bg, false, min, move), "nicht vorn (WA_INACTIVE, WM_KILLFOCUS): frei");
    check(!Window::capture_decision(want, bg, fg, true, move), "verkleinert: frei");
    check(!Window::capture_decision(want, bg, fg, min, true), "Fenster wird gezogen (WM_ENTERSIZEMOVE): frei");
    check(!Window::capture_decision(want, true, fg, min, move), "Hintergrundmodus: nie");

    set_background_mode();
    Window w("nfsu test mouse", 320, 240, false);
    RECT before, after;
    GetClipCursor(&before);
    w.set_mouse_capture(true);
    SendMessageA(w.handle(), WM_ENTERSIZEMOVE, 0, 0);
    SendMessageA(w.handle(), WM_EXITSIZEMOVE, 0, 0);
    pump(w);
    GetClipCursor(&after);
    check(!w.mouse_captured() && EqualRect(&before, &after) != FALSE,
          "Testfenster fängt nicht ein, Cursorgrenze bleibt");
    const RECT r = w.client_screen_rect();
    check(r.right - r.left == 320 && r.bottom - r.top == 240, "Fangrechteck = Zeichenfläche 320x240");
    w.set_mouse_capture(false);
}

// 6. Ränder: Bildkante genau bei ui_rect, Randpixel unscharf (getönt, dunkler als der Inhalt) bzw. schwarz.
NFSU_TEST(display_borders) {
    set_background_mode();
    Window w("nfsu test borders", 1920, 1080, false);
    Device d(w.handle(), w.width(), w.height());
    if (d.width() != 1920 || d.height() != 1080) d.set_windowed(1920, 1080);
    BorderFill border(d.get());
    const ScreenRect ui = ui_rect(d.width(), d.height(), true);
    check(ui.x == 320 && ui.y == 60 && ui.w == 1280 && ui.h == 960, "1920x1080: Oberfläche 1280x960 bei (320, 60)");

    std::vector<uint32_t> img[2];
    for (int k = 0; k < 2; ++k) {
        if (!d.begin_frame(0xff000000)) continue;
        // Synthetischer Inhalt: linke Hälfte rot, rechte Hälfte grün, ganz im 4:3-Rechteck.
        d.get()->set_scissor_enabled(true);
        d.get()->set_scissor(320, 60, 640, 960);
        d.get()->clear(render::ClearPlanes::Color, 0xffc82828);
        d.get()->set_scissor(960, 60, 640, 960);
        d.get()->clear(render::ClearPlanes::Color, 0xff28c828);
        d.get()->set_scissor_enabled(false);
        border.draw(ui, d.width(), d.height(), k == 0);
        d.end_frame();
        check(read_back(d, img[k]) && d.width() == 1920, "Bild aus dem Bildpuffer gelesen");
    }
    if (img[0].size() != size_t(1920) * 1080 || img[1].size() != img[0].size()) return;
    auto px = [&](int k, int x, int y) { return img[k][size_t(y) * 1920 + x] & 0xffffff; };
    check(px(0, 320, 500) == 0xc82828 && px(0, 1599, 500) == 0x28c828, "Bildkante: x=320 und x=1599 sind Inhalt");
    check(px(1, 319, 500) == 0 && px(1, 1600, 500) == 0 && px(1, 50, 500) == 0, "schwarz: Randpixel 0");
    const uint32_t l = px(0, 100, 500), r = px(0, 1800, 500);
    check(((l >> 16) & 0xff) > ((l >> 8) & 0xff) && ((r >> 8) & 0xff) > ((r >> 16) & 0xff),
          "unscharf: links rot getönt, rechts grün getönt (Kopie des Bildes)");
    check(brightness(l) > 0 && brightness(l) < brightness(px(0, 600, 500)), "unscharf: dunkler als der Inhalt");
    check(px(0, 600, 500) == px(1, 600, 500), "Inhalt mit beiden Randarten gleich");
}

// 9. Geräteverlust: test_render_backend.cpp, render_resize.

#ifdef _WIN32
// 10a. Taskleisten-Klick auf ein Hintergrundfenster (#3751): Aktivierung und Verkleinern/Wiederherstellen zählen, alles
// andere nicht. Das Holen selbst zeigt ein Fenster und läuft hier nicht (Nachweis am echten Lauf, #3751).
NFSU_TEST(display_taskbar_click) {
    check(Window::is_taskbar_click(WM_ACTIVATE, WA_ACTIVE) && Window::is_taskbar_click(WM_ACTIVATE, WA_CLICKACTIVE),
          "Aktivierung holt das Fenster");
    check(!Window::is_taskbar_click(WM_ACTIVATE, WA_INACTIVE), "Deaktivierung nicht");
    check(
        Window::is_taskbar_click(WM_SYSCOMMAND, SC_RESTORE | 2) && Window::is_taskbar_click(WM_SYSCOMMAND, SC_MINIMIZE),
        "Wiederherstellen und Verkleinern (untere Bits der Systembefehle ignorieren)");
    check(!Window::is_taskbar_click(WM_SYSCOMMAND, SC_MAXIMIZE) && !Window::is_taskbar_click(WM_KEYDOWN, VK_RETURN),
          "Vergrößern und Tasten nicht");
}
#endif

// 10. Hintergrundmodus: Fenster nie im Vordergrund, Vordergrund unverändert.
NFSU_TEST(display_background_foreground) {
    set_background_mode();
    const HWND before = GetForegroundWindow();
    {
        Window w("nfsu test background", 320, 240);  // sichtbar, aber im Hintergrundmodus
        pump(w);
        check(GetForegroundWindow() != w.handle(), "Hintergrund: Fenster nicht vorn");
        const auto offscreen = [&] { return MonitorFromWindow(w.handle(), MONITOR_DEFAULTTONULL) == nullptr; };
        check(offscreen() && IsWindowVisible(w.handle()) && !w.minimized(),
              "außerhalb aller Bildschirme, gilt als nicht verkleinert (D3D9 zeichnet weiter)");
        w.set_borderless();
        check(offscreen(), "randlos bleibt außerhalb");
        w.set_windowed(400, 300);
        check(GetForegroundWindow() != w.handle() && offscreen(), "nach Moduswechsel nicht vorn, weiter außerhalb");
        check(w.width() == 400 && w.height() == 300, "Zeichenfläche folgt der gewünschten Größe");
    }
    check(GetForegroundWindow() == before, "Vordergrundfenster unverändert");
}
