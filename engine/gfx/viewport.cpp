#include "gfx/viewport.h"

#include <cmath>

#include "re/scale.h"

namespace nfsu {

const char* window_mode_name(WindowMode m) {
    switch (m) {
        case WindowMode::Windowed:
            return "windowed";
        case WindowMode::Borderless:
            return "borderless";
        case WindowMode::Exclusive:
            return "exclusive";
    }
    return "?";
}

bool parse_window_mode(const std::string& s, WindowMode& out) {
    if (s == "windowed" || s == "window")
        out = WindowMode::Windowed;
    else if (s == "borderless" || s == "fullscreen")
        out = WindowMode::Borderless;
    else if (s == "exclusive")
        out = WindowMode::Exclusive;
    else
        return false;
    return true;
}

ScreenRect ui_rect(int screen_w, int screen_h, bool integer_scale, int virt_w, int virt_h) {
    ScreenRect r;
    if (screen_w <= 0 || screen_h <= 0 || virt_w <= 0 || virt_h <= 0) return r;
    // 10-%-Regel und 25-%-Grenze aus common/ (re/scale.h, HANDBUCH.md Abschnitt 5). 1,875 bei 1440 Zeilen wird 2
    // (ragt 6,7 % über); 1,6 bei 768 Zeilen bleibt 1,6 statt 1 (der Autor: "das menu war zu klein"). Der Ursprung liegt
    // auf ganzen Pixeln.
    const re::Fit f = re::fit(screen_w, screen_h, virt_w, virt_h, integer_scale);
    r = {f.x, f.y, float(virt_w) * f.scale, float(virt_h) * f.scale};
    return r;
}

void default_window_size(int work_w, int work_h, int frame_w, int frame_h, int& w, int& h) {
    int k = 1;
    while (kVirtualWidth * (k + 1) + frame_w <= work_w && kVirtualHeight * (k + 1) + frame_h <= work_h) ++k;
    w = kVirtualWidth * k;
    h = kVirtualHeight * k;
}

}  // namespace nfsu
