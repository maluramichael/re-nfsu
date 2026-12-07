#include "display.h"

#include <windows.h>

#include "core/log.h"
#include "gfx/device.h"
#include "platform/window.h"

namespace nfsu::app {
Display::Display(const DisplaySettings& settings, bool automated, const std::string& ini_path)
    : s_(settings), automated_(automated), ini_path_(ini_path) {
    if (s_.width <= 0 || s_.height <= 0) {
        // Vorgabe: größtes Vielfaches von 640x480 auf der Arbeitsfläche des Hauptmonitors (das Fenster gibt es noch
        // nicht, es entsteht dort).
        RECT work = {0, 0, 1024, 768};
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        int fw = 0, fh = 0;
        Window::frame_size(fw, fh);
        default_window_size(work.right - work.left, work.bottom - work.top, fw, fh, s_.width, s_.height);
    }
}

void Display::initial_size(int& w, int& h) const {
    w = s_.width;
    h = s_.height;
}

void Display::open(Window& window, Device& device) {
    current_ = WindowMode::Windowed;
    if (automated_) s_.mode = WindowMode::Windowed;  // Hintergrundmodus: nie Vollbild
    if (s_.mode != WindowMode::Windowed) apply(window, device, s_.mode);
    log_line("Anzeige: %s, Fenster %dx%d, Bildpuffer %dx%d, Oberfläche %s, Ränder %s", window_mode_name(current_),
             s_.width, s_.height, device.width(), device.height(), s_.integer_scale ? "ganzzahlig" : "frei",
             s_.blur_borders ? "unscharf" : "schwarz");
}

void Display::apply(Window& window, Device& device, WindowMode mode) {
    // Vom exklusiven Vollbild zurück: erst das Gerät ins Fenster, dann das Fenster umbauen.
    if (device.exclusive() && mode != WindowMode::Exclusive) device.set_windowed(window.width(), window.height());
    if (mode == WindowMode::Exclusive) {
        int mw = 0, mh = 0;
        window.monitor_size(mw, mh);
        D3DDISPLAYMODE dm = {};
        if (device.find_mode(mw, mh, dm)) {
            window.set_popup(int(dm.Width), int(dm.Height));
            if (device.set_exclusive(dm)) {
                window.take_resized();
                current_ = mode;
                log_line("Anzeige: exklusiv %ux%u %u Hz", dm.Width, dm.Height, dm.RefreshRate);
                return;
            }
        }
        log_line("Anzeige: exklusives Vollbild geht nicht, randlos");
        mode = WindowMode::Borderless;
    }
    if (mode == WindowMode::Borderless)
        window.set_borderless();
    else
        window.set_windowed(s_.width, s_.height);
    device.set_windowed(window.width(), window.height());
    window.take_resized();
    current_ = mode;
    log_line("Anzeige: %s, Bildpuffer %dx%d", window_mode_name(mode), device.width(), device.height());
}

void Display::toggle(Window& window, Device& device) {
    if (automated_) return;  // Hintergrundmodus: Alt+Enter wirkungslos
    if (current_ == WindowMode::Windowed) {
        s_.width = window.width();  // gezogene Fenstergröße für die Rückkehr merken
        s_.height = window.height();
        apply(window, device, s_.fullscreen);
    } else {
        apply(window, device, WindowMode::Windowed);
    }
    s_.mode = current_;
    save(window);
}

void Display::request(const DisplaySettings& wanted) {
    if (automated_) return;
    pending_ = pending_ || wanted.mode != current_ || wanted.width != s_.width || wanted.height != s_.height;
    s_ = wanted;
    Settings file;
    load_settings(ini_path_, file);
    file.display = s_;
    if (!save_settings(ini_path_, file)) log_line("Anzeige: %s nicht schreibbar", ini_path_.c_str());
}

void Display::apply_request(Window& window, Device& device) {
    if (!pending_) return;
    pending_ = false;
    apply(window, device, s_.mode);
    s_.mode = current_;  // exklusiv kann auf randlos zurückfallen
}

void Display::save_options(const GameOptions& options) {
    if (automated_) return;
    Settings file;
    load_settings(ini_path_, file);
    file.options = options;
    if (!save_settings(ini_path_, file)) log_line("Optionen: %s nicht schreibbar", ini_path_.c_str());
}

ScreenRect Display::ui_rect(const Device& device) const {
    return nfsu::ui_rect(device.width(), device.height(), s_.integer_scale);
}

void Display::save(const Window& window) {
    if (automated_) return;
    if (current_ == WindowMode::Windowed && !window.minimized() && window.width() > 0) {
        s_.width = window.width();
        s_.height = window.height();
    }
    s_.mode = current_;
    Settings file;
    load_settings(ini_path_, file);  // der Rest der Datei (z. B. skip_intro) bleibt, wie er dort steht
    file.display = s_;
    if (!save_settings(ini_path_, file)) log_line("Anzeige: %s nicht schreibbar", ini_path_.c_str());
}

}  // namespace nfsu::app
