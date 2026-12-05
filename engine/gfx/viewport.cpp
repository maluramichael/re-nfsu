#include "gfx/viewport.h"

#include <cmath>

namespace nfsu {

const char* window_mode_name(WindowMode m) {
    switch (m) {
        case WindowMode::Windowed: return "windowed";
        case WindowMode::Borderless: return "borderless";
        case WindowMode::Exclusive: return "exclusive";
    }
    return "?";
}

bool parse_window_mode(const std::string& s, WindowMode& out) {
    if (s == "windowed" || s == "window") out = WindowMode::Windowed;
    else if (s == "borderless" || s == "fullscreen") out = WindowMode::Borderless;
    else if (s == "exclusive") out = WindowMode::Exclusive;
    else return false;
    return true;
}

ScreenRect ui_rect(int screen_w, int screen_h, bool integer_scale, int virt_w, int virt_h) {
    ScreenRect r;
    if (screen_w <= 0 || screen_h <= 0 || virt_w <= 0 || virt_h <= 0) return r;
    const float sx = float(screen_w) / float(virt_w), sy = float(screen_h) / float(virt_h);
    float s = sx < sy ? sx : sy;
    // 1,875 bei 1440 Zeilen wird 2 (ragt 6,7 % über). 25-%-Grenze (re-playbook HANDBUCH.md Abschnitt 5, aus
    // re-gruntz fit_view): würde Abrunden um mehr als ein Viertel verkleinern, bleibt der Faktor gebrochen; 1,6 bei
    // 768 Zeilen bleibt 1,6 statt 1 (der Autor: "das menu war zu klein"). Ganzzahlig greift damit praktisch ab 2.
    if (integer_scale && s >= 1) {
        const float down = std::floor(s), up = std::floor(s + 0.5f);
        const bool fits = float(virt_w) * up <= float(screen_w) * 1.1f && float(virt_h) * up <= float(screen_h) * 1.1f;
        const float k = up > down && fits ? up : down;
        if (k >= 0.75f * s) s = k;
    }
    r.w = float(virt_w) * s;
    r.h = float(virt_h) * s;
    // Ganze Pixel für den Ursprung: sonst liegen die Texel bei ganzzahligem Faktor zwischen den Pixeln.
    r.x = std::floor((float(screen_w) - r.w) * 0.5f);
    r.y = std::floor((float(screen_h) - r.h) * 0.5f);
    return r;
}

void default_window_size(int work_w, int work_h, int frame_w, int frame_h, int& w, int& h) {
    int k = 1;
    while (kVirtualWidth * (k + 1) + frame_w <= work_w && kVirtualHeight * (k + 1) + frame_h <= work_h) ++k;
    w = kVirtualWidth * k;
    h = kVirtualHeight * k;
}

}  // namespace nfsu
