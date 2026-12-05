#include "display.h"

#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>

#include "core/file.h"
#include "core/log.h"
#include "gfx/device.h"
#include "options.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}
}  // namespace

void parse_display_ini(const std::string& text, DisplaySettings& s) {
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        const size_t c = line.find_first_of("#;");
        if (c != std::string::npos) line.erase(c);
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trim(line.substr(0, eq)), value = trim(line.substr(eq + 1));
        WindowMode m;
        if (key == "window" && parse_window_mode(value, m)) s.mode = m;
        else if (key == "fullscreen" && parse_window_mode(value, m) && m != WindowMode::Windowed) s.fullscreen = m;
        else if (key == "width" && std::atoi(value.c_str()) >= 320) s.width = std::atoi(value.c_str());
        else if (key == "height" && std::atoi(value.c_str()) >= 240) s.height = std::atoi(value.c_str());
        else if (key == "integer" && (value == "0" || value == "1")) s.integer_scale = value == "1";
        else if (key == "borders" && (value == "blur" || value == "black")) s.blur_borders = value == "blur";
    }
    if (s.mode != WindowMode::Windowed) s.fullscreen = s.mode;
}

std::string format_display_ini(const DisplaySettings& s) {
    char buf[512];
    std::snprintf(buf, sizeof(buf),
                  "# Anzeige von nfsu.exe, schreibt das Spiel selbst (Alt+Enter, Beenden). Erklärung: app/display.h\n"
                  "window = %s\nfullscreen = %s\nwidth = %d\nheight = %d\ninteger = %d\nborders = %s\n",
                  window_mode_name(s.mode), window_mode_name(s.fullscreen), s.width, s.height, s.integer_scale ? 1 : 0,
                  s.blur_borders ? "blur" : "black");
    return buf;
}

Display::Display(const Options& opt) {
    automated_ = opt.background;  // Hintergrundmodus (-shot, -quit, -background, NFSU_BACKGROUND)
    ini_path_ = path_join(exe_directory(), "nfsu.ini");
    if (automated_) {
        s_.width = 1024;
        s_.height = 768;
        s_.integer_scale = false;
    } else {
        std::ifstream f(ini_path_, std::ios::binary);
        if (f) {
            std::ostringstream text;
            text << f.rdbuf();
            parse_display_ini(text.str(), s_);
        }
    }
    // Kommandozeile geht vor
    WindowMode m;
    if (!opt.window.empty() && parse_window_mode(opt.window, m)) {
        s_.mode = m;
        if (m != WindowMode::Windowed) s_.fullscreen = m;
    }
    if (opt.res_width > 0 && opt.res_height > 0) {
        s_.width = opt.res_width;
        s_.height = opt.res_height;
    }
    if (opt.integer_scale >= 0) s_.integer_scale = opt.integer_scale != 0;
    if (!opt.borders.empty()) s_.blur_borders = opt.borders == "blur";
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
    if (mode == WindowMode::Borderless) window.set_borderless();
    else window.set_windowed(s_.width, s_.height);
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
    std::ofstream f(ini_path_, std::ios::binary | std::ios::trunc);
    if (f) f << format_display_ini(s_);
    else log_line("Anzeige: %s nicht schreibbar", ini_path_.c_str());
}

}  // namespace nfsu::app
