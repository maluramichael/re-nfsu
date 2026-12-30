#pragma once
#include <bitset>
#include <string>

#include "platform/os.h"

namespace nfsu {

// Mouse for the menus: position in pixels of the back buffer. moved and clicked (left button pressed, also when it was
// released within the same frame), drag and wheel count since the last Window::take_mouse.
struct MouseState {
    int x = 0, y = 0;
    bool inside = false;  // over the client area
    bool moved = false;
    bool clicked = false;
    bool held = false;           // left button down
    int drag_x = 0, drag_y = 0;  // way with the left button held
    bool wheel = false;          // the wheel was turned
};

// Hauptfenster mit Nachrichtenschleife und Tastenzustand. Unter Windows Win32 (window_win32.cpp), sonst SDL2
// (window_sdl.cpp, OpenGL-Fenster). Den Fenstermodus stellt app/display.cpp über
// set_windowed/set_borderless/set_popup um (Namen wie in re-sacredgold, engine/platform/window.h dort).
class Window {
public:
    // visible = false: unsichtbares Fenster (Tests mit D3D9-Gerät, Nachrichten per SendMessage).
    Window(const std::string& title, int width, int height, bool visible = true);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Handles the waiting messages, false once the window is closed. A key changes at most once per call: whoever reads
    // key_down once per frame sees every press, however long the frame took. A second change waits for the next call.
    bool pump_messages();
    // Das Fenster soll schließen (X, Alt+F4, SDL_QUIT) und der aktive Modus darf nachfragen. Im Hintergrund- und
    // Zuschauermodus schließt es sofort wie bisher.
    bool take_close_request() {
        const bool r = close_requested_;
        close_requested_ = false;
        return r;
    }

    // Win32: HWND. SDL: SDL_Window*.
    HWND handle() const { return hwnd_; }
    void set_title(const std::string& title);
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Die Maustasten zählen mit (VK_LBUTTON, VK_RBUTTON). take_release: true einmalig, nachdem eine Taste
    // losgelassen wurde, auch wenn Drücken und Loslassen im selben Bild kamen. forget_releases: alles davor
    // verwerfen, auch Tasten, die jetzt noch gedrückt sind (zum Überspringen von Filmen).
    bool take_release(int virtual_key);
    void forget_releases();
    // Escape schließt das Fenster (Standard). Das Rennen schaltet das ab und nutzt Escape für die Pause.
    void set_escape_closes(bool on) { escape_closes_ = on; }
    bool escape_closes() const { return escape_closes_; }
    // Getippte Zeichen (WM_CHAR, auch 8 Rücktaste, 13 Eingabe, 27 Escape) seit dem letzten Aufruf, höchstens die
    // letzten 64.
    std::string take_chars() {
        std::string out;
        out.swap(chars_);
        return out;
    }

    // Mouse for the menus. Hidden and scripted runs ignore the real mouse (background mode, spectator, ignore_mouse),
    // there only the inject_ functions count.
    MouseState take_mouse() {
        const MouseState m = mouse_;
        mouse_.moved = mouse_.clicked = mouse_.wheel = false;
        mouse_.drag_x = mouse_.drag_y = 0;
        return m;
    }
    void ignore_mouse(bool on) { ignore_mouse_ = on; }
    // From the program (-keys mouse:x,y, tests), in pixels of the back buffer.
    void inject_mouse(int x, int y) { mouse_at(x, y); }
    void inject_click(int x, int y);
    void inject_drag(int dx, int dy);
    void inject_wheel() { mouse_.wheel = true; }
    // The menu draws its own pointer: hide the one of the system over the client area.
    void set_own_pointer(bool on);
    bool own_pointer() const { return own_pointer_; }

    // Eingaben aus dem Programm (Autopilot) wie von der Tastatur: sie gehen durch dieselbe Nachrichtenbehandlung.
    void inject_key(int virtual_key, bool down);
    void inject_char(char c);
    // Zuschauen (-showcase): echte Tasten und Maustasten ändern nichts, Escape und Schließen beenden.
    void set_spectator(bool on) { spectator_ = on; }
    // Fenster mit Außenmaß w x h bei (x, y) zeigen, ohne Fokus und nicht dauerhaft oben (re-playbook Abschnitt 31).
    void show_tile(int x, int y, int w, int h);

    // true einmalig nach einer Größenänderung.
    bool take_resized();
    // true einmalig nach Alt+Enter (die Eingabetaste kommt dabei nicht in key_down an).
    bool take_fullscreen_toggle();

    // Fenstermodus. Windowed: mit Rahmen, Zeichenfläche w x h, mittig auf der Arbeitsfläche des Monitors.
    // Borderless: ohne Rahmen über den ganzen Monitor. Popup: ohne Rahmen bei (0, 0) in w x h (vor dem exklusiven
    // Vollbild von Direct3D 9).
    void set_windowed(int client_width, int client_height);
    void set_borderless();
    void set_popup(int w, int h);
    bool minimized() const;
    // Arbeitsfläche des Monitors, auf dem das Fenster liegt, und Breite/Höhe des Rahmens um die Zeichenfläche.
    void work_area(int& w, int& h) const;
    void monitor_size(int& w, int& h) const;
    static void frame_size(int& w, int& h);
    // Arbeitsfläche des Hauptmonitors, bevor es ein Fenster gibt (für die Vorgabegröße).
    static void primary_work_area(int& w, int& h);

    // Maus einfangen: solange want gilt und das Fenster vorn und nicht verkleinert ist, bleibt der Zeiger in der
    // Zeichenfläche (ClipCursor) und ist dort ausgeblendet. Sonst frei. Je Bild aufrufen: holt das Einfangen nach
    // Alt-Tab, Verschieben oder Moduswechsel nach und gibt es frei, sobald das Fenster nicht mehr vorn ist.
    void set_mouse_capture(bool want);
    bool mouse_captured() const { return captured_; }
    // Entscheidung ohne Seiteneffekt (getestet in tests/test_display.cpp, dort nie ClipCursor): einfangen nur,
    // wenn der Modus es will, nicht im Hintergrundmodus, Fenster vorn, nicht verkleinert, nicht gezogen.
    static bool capture_decision(bool want, bool background, bool foreground, bool minimized, bool moving);
    // Zeichenfläche in Bildschirmkoordinaten (das Rechteck für ClipCursor).
    RECT client_screen_rect() const;

#ifdef _WIN32
    // Hintergrundmodus (#3751, re-playbook HANDBUCH 18): ein Klick auf das Symbol in der Taskleiste (Aktivierung oder
    // Verkleinern/Wiederherstellen) holt das Fenster ohne Fokus auf den Hauptbildschirm, Schließen (X) schickt es
    // wieder hinaus, der Lauf geht weiter. Von selbst kommt es nie hervor. Reine Entscheidung, ohne Seiteneffekt
    // (getestet in tests/test_display.cpp). Nur Windows kennt Taskleiste und Fensternachrichten.
    static bool is_taskbar_click(UINT msg, WPARAM wp);
#endif

private:
#ifdef _WIN32
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);
    void reveal(bool show);
    void place(DWORD style, int x, int y, int w, int h);
#else
    void handle_event(const void* sdl_event);  // SDL_Event
    void place_sdl(int x, int y, int w, int h, bool bordered);
    void refresh_size();
    void show_system_pointer() const;
    void real_mouse_at(int x, int y);
#endif
    void update_capture();
    bool real_mouse_counts() const;
    void mouse_at(int x, int y);
    void mouse_gone();

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool resized_ = false;
    bool closed_ = false;
    bool close_requested_ = false;
    bool keys_[256] = {};
    std::string chars_;
    bool released_[256] = {};  // losgelassen und noch nicht abgeholt
    bool stale_[256] = {};     // beim letzten forget_releases schon gedrückt
    void release_key(int virtual_key);
    std::bitset<256> changed_keys_;  // since the start of this pump_messages
    bool must_wait(int virtual_key, bool down);
    MouseState mouse_;
    bool ignore_mouse_ = false;
    bool own_pointer_ = false;
    bool escape_closes_ = true;
    bool spectator_ = false;
#ifdef _WIN32
    bool injected_ = false;  // die Nachricht kommt gerade aus inject_*
    bool tracking_ = false;  // WM_MOUSELEAVE is ordered
#else
    bool focused_ = true;
    bool visible_ = true;
    unsigned int id_ = 0;  // SDL-Fenster-ID, ordnet Ereignisse zu
#endif
    bool toggle_requested_ = false;
    bool want_capture_ = false;
    bool captured_ = false;
    bool moving_ = false;  // zwischen WM_ENTERSIZEMOVE und WM_EXITSIZEMOVE
#ifdef _WIN32
    bool offscreen_ = false;  // Hintergrundmodus, sichtbar angelegt und außerhalb der Bildschirme
    bool revealed_ = false;   // aus dem Hintergrund per Taskleiste geholt
#endif
};

}  // namespace nfsu
