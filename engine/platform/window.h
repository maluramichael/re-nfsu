#pragma once
#include <windows.h>

#include <string>

namespace nfsu {

// Hauptfenster mit Nachrichtenschleife und Tastenzustand.
class Window {
public:
    Window(const std::string& title, int width, int height);
    ~Window();
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    // Arbeitet alle anstehenden Nachrichten ab. false, sobald das Fenster geschlossen wurde.
    bool pump_messages();

    HWND handle() const { return hwnd_; }
    int width() const { return width_; }
    int height() const { return height_; }
    bool key_down(int virtual_key) const { return keys_[virtual_key & 0xff]; }
    // Escape schließt das Fenster (Standard). Das Rennen schaltet das ab und nutzt Escape für die Pause.
    void set_escape_closes(bool on) { escape_closes_ = on; }

    // true einmalig nach einer Größenänderung.
    bool take_resized();

private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT handle_message(UINT, WPARAM, LPARAM);

    HWND hwnd_ = nullptr;
    int width_ = 0;
    int height_ = 0;
    bool resized_ = false;
    bool closed_ = false;
    bool keys_[256] = {};
    bool escape_closes_ = true;
};

}  // namespace nfsu
