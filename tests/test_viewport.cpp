// Anzeige: Lage der 640x480-Oberfläche mit Ganzzahlregel, Vorgabegröße des Fensters (gfx/viewport).
#include <string>

#include "check.h"
#include "gfx/viewport.h"

using namespace nfsu;
using nfsu::test::check;

namespace {
bool same(const ScreenRect& r, float x, float y, float w, float h) {
    return r.x == x && r.y == y && r.w == w && r.h == h;
}
}  // namespace

NFSU_TEST(viewport_ui_rect) {
    check(same(ui_rect(1024, 768, false), 0, 0, 1024, 768), "1024x768 frei: füllt den Schirm (Faktor 1,6)");
    check(same(ui_rect(1024, 768, true), 0, 0, 1024, 768),
          "1024x768 ganzzahlig: 2 ragte 25 % über, 1 wäre zu klein, 1,6");
    check(same(ui_rect(2000, 855, true), 430, 0, 1140, 855),
          "2000x855: 1,78, abrunden auf 1 wäre unter 75 %, gebrochen");
    check(same(ui_rect(1280, 960, true), 0, 0, 1280, 960), "1280x960 ganzzahlig: genau 2");
    check(same(ui_rect(1600, 900, true), 160, -30, 1280, 960), "1600x900: 1,875 wird 2, ragt 6,7 % über");
    check(same(ui_rect(1920, 1080, true), 320, 60, 1280, 960), "1920x1080: 2,25 wird 2");
    check(same(ui_rect(1920, 1080, false), 240, 0, 1440, 1080), "1920x1080 frei: 4:3 mittig, 2,25");
    check(same(ui_rect(2560, 1440, true), 320, 0, 1920, 1440), "2560x1440: genau 3");
    check(same(ui_rect(3840, 2160, true), 640, 120, 2560, 1920), "3840x2160: 4,5, 5 ragte 11 % über, also 4");
    const ScreenRect small = ui_rect(600, 400, true);
    check(small.h == 400 && small.x == 33 && small.y == 0, "600x400: Faktor 0,83 bleibt (unter 1 nicht runden)");
    check(same(ui_rect(0, 768, true), 0, 0, 0, 0), "leerer Schirm: leeres Rechteck");
}

NFSU_TEST(viewport_window_size) {
    int w = 0, h = 0;
    default_window_size(1920, 1040, 16, 39, w, h);
    check(w == 1280 && h == 960, "1080p mit Taskleiste: 1280x960");
    default_window_size(1024, 738, 8, 31, w, h);
    check(w == 640 && h == 480, "1024x768 (XP): 640x480");
    default_window_size(2560, 1400, 16, 39, w, h);
    check(w == 1280 && h == 960, "1440p: 1920x1440 passt nicht, 1280x960");
    default_window_size(3840, 2100, 16, 39, w, h);
    check(w == 2560 && h == 1920, "2160p: 2560x1920");
    WindowMode m = WindowMode::Windowed;
    check(parse_window_mode("borderless", m) && m == WindowMode::Borderless, "borderless lesen");
    check(!parse_window_mode("vollbild", m) && m == WindowMode::Borderless, "Unbekanntes lässt den Wert stehen");
}
