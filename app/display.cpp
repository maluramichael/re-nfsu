#include "display.h"

#include "core/log.h"
#include "gfx/device.h"
#include "platform/window.h"

namespace nfsu::app {
Display::Display(const DisplaySettings& settings, bool automated, const std::string& ini_path)
    : s_(settings), automated_(automated), ini_path_(ini_path) {
    if (s_.width <= 0 || s_.height <= 0) {
        // Vorgabe: größtes Vielfaches von 640x480 auf der Arbeitsfläche des Hauptmonitors (das Fenster gibt es noch
        // nicht, es entsteht dort).
        int work_w = 0, work_h = 0;
        Window::primary_work_area(work_w, work_h);
        int fw = 0, fh = 0;
        Window::frame_size(fw, fh);
        default_window_size(work_w, work_h, fw, fh, s_.width, s_.height);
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
    device.set_vsync(s_.vsync);
    log_line("Anzeige: %s, Fenster %dx%d, Bildpuffer %dx%d, Oberfläche %s, Ränder %s, VSync %s",
             window_mode_name(current_), s_.width, s_.height, device.width(), device.height(),
             s_.integer_scale ? "ganzzahlig" : "frei", s_.blur_borders ? "unscharf" : "schwarz",
             s_.vsync ? "an" : "aus");
}

void Display::apply(Window& window, Device& device, WindowMode mode) {
    // Vom exklusiven Vollbild zurück: erst das Gerät ins Fenster, dann das Fenster umbauen.
    if (device.exclusive() && mode != WindowMode::Exclusive) device.set_windowed(window.width(), window.height());
    if (mode == WindowMode::Exclusive) {
        int mw = 0, mh = 0;
        window.monitor_size(mw, mh);
        DisplayMode dm = {};
        if (device.find_mode(mw, mh, dm)) {
            window.set_popup(dm.width, dm.height);
            if (device.set_exclusive(dm)) {
                window.take_resized();
                current_ = mode;
                log_line("Anzeige: exklusiv %dx%d %u Hz", dm.width, dm.height, dm.refresh_rate);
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
    const bool renderer_changed = wanted.renderer != s_.renderer;
    const bool window = wanted.mode != current_ || wanted.width != s_.width || wanted.height != s_.height;
    pending_window_ = pending_window_ || window;
    pending_ = pending_ || pending_window_ || wanted.vsync != s_.vsync;
    s_ = wanted;
    Settings file;
    load_settings(ini_path_, file);
    const render::Backend saved_renderer = file.display.renderer;
    file.display = s_;
    if (!renderer_changed) file.display.renderer = saved_renderer;
    if (!save_settings(ini_path_, file)) log_line("Display: %s is not writable", ini_path_.c_str());
}

void Display::request_live(const DisplaySettings& wanted) {
    if (automated_) return;
    const bool vsync_changed = wanted.vsync != s_.vsync;
    if (s_.integer_scale == wanted.integer_scale && s_.blur_borders == wanted.blur_borders && !vsync_changed) return;
    s_.integer_scale = wanted.integer_scale;
    s_.blur_borders = wanted.blur_borders;
    s_.vsync = wanted.vsync;
    if (vsync_changed) pending_ = true;
    Settings file;
    load_settings(ini_path_, file);
    file.display.integer_scale = s_.integer_scale;
    file.display.blur_borders = s_.blur_borders;
    file.display.vsync = s_.vsync;
    if (!save_settings(ini_path_, file)) log_line("Display: %s is not writable", ini_path_.c_str());
}

void Display::apply_request(Window& window, Device& device) {
    if (!pending_) return;
    pending_ = false;
    device.set_vsync(s_.vsync);
    if (pending_window_) {
        pending_window_ = false;
        apply(window, device, s_.mode);
        s_.mode = current_;  // exklusiv kann auf randlos zurückfallen
    }
}

void Display::save_options(const GameOptions& options) {
    if (automated_) return;
    Settings file;
    load_settings(ini_path_, file);
    file.options = options;
    if (!save_settings(ini_path_, file)) log_line("Optionen: %s nicht schreibbar", ini_path_.c_str());
}

void Display::save_graphics(const GraphicsSettings& graphics) {
    if (automated_) return;
    Settings file;
    load_settings(ini_path_, file);
    file.graphics = graphics;
    if (!save_settings(ini_path_, file)) log_line("Grafik: %s nicht schreibbar", ini_path_.c_str());
}

void Display::set_renderer(render::Backend renderer) {
    s_.renderer = renderer;
    if (automated_) return;
    Settings file;
    load_settings(ini_path_, file);
    file.display.renderer = renderer;
    if (!save_settings(ini_path_, file)) log_line("Anzeige: %s nicht schreibbar", ini_path_.c_str());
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
    const render::Backend saved_renderer = file.display.renderer;
    file.display = s_;
    file.display.renderer = saved_renderer;  // a run-only -renderer override does not persist
    if (!save_settings(ini_path_, file)) log_line("Display: %s is not writable", ini_path_.c_str());
}

}  // namespace nfsu::app
