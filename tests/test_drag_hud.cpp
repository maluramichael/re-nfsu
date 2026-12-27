// Rennanzeige im Drag (hud/hud_drag.cpp) über drag_HUD_test.fng.
#include <string>

#include "check.h"
#include "hud/hud.h"
#include "hud/hud_model.h"
#include "hud/track_map.h"
#include "physics/drag_shift.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST_DATA(drag_hud_model) {
    const std::vector<frontend::FengPackage> packages = hud::load_ingame_packages(game_dir);
    const frontend::FengPackage* p = frontend::find_package(packages, "drag_HUD_test.fng");
    check(p != nullptr, "drag_HUD_test.fng in INGAMEB.BUN");
    if (!p) return;
    hud::HudSettings settings;
    settings.drag = true;
    hud::HudModel model(*p, settings);

    hud::HudState s;
    s.drag = true;
    s.gear = 1;
    s.rpm = 6900;
    s.shift_up_rpm = 7000;
    s.shift_window = 400;
    s.racers = 4;
    s.engine_heat = 0.3f;
    model.update(s, 1.0f / 60.0f);
    const hud::HudScreen& screen = model.screen();
    auto shown = [&](const char* name) {
        const int o = screen.find(name);
        return o >= 0 && screen.visible(o);
    };
    const hud::HudMask m = model.mask();
    check((m.lo & 0x20000000u) && (m.lo & 0x40) && !(m.lo & 0x508), "Maske: Tacho und Hitze, keine Runden");
    check(shown("3rdPersonNeedle") && shown("heat_lines") && shown("Shift_light"),
          "Tacho, Hitzeskala und Schaltlicht an");
    check(shown("heat_2") && !shown("heat_3") && !shown("konopaoverheat(119)"),
          "Hitze 0.3: zwei Balken, kein Warnzeichen");
    check(!shown("ShiftMessage"), "ohne Schaltung keine Meldung");
    check((screen.color(screen.find("Shift_light")) & 0xffffff) == 0x00ff00, "im Fenster grün");

    s.rpm = 5000;
    model.update(s, 1.0f / 60.0f);
    check(!shown("Shift_light"), "weit unter dem Fenster aus");

    s.engine_heat = 0.8f;
    s.shift_message = drag::kPerfectShiftLabel;
    s.shift_message_count = 1;
    model.update(s, 1.0f / 60.0f);
    check(shown("heat_6") && !shown("heat_7") && shown("konopaoverheat(119)"),
          "Hitze 0.8: sechs Balken und Warnzeichen");
    check(shown("ShiftMessage"), "Schaltmeldung erscheint");
    for (int i = 0; i < 600; ++i) model.update(s, 1.0f / 60.0f);
    check(!shown("ShiftMessage"), "und verschwindet wieder");

    s.race_over = true;
    s.race_over_label = 0xa4c878f6;
    model.update(s, 1.0f / 60.0f);
    check(shown("RaceOverMessage"), "Rennende-Meldung");
}

// The line of the track with Start and Finish: right of the screen as in the original, the option brings it in.
NFSU_TEST_DATA(drag_track_line) {
    const std::vector<frontend::FengPackage> packages = hud::load_ingame_packages(game_dir);
    const frontend::FengPackage* p = frontend::find_package(packages, "drag_HUD_test.fng");
    check(p != nullptr, "drag_HUD_test.fng in INGAMEB.BUN");
    if (!p) return;
    hud::HudSettings settings;
    settings.drag = true;
    settings.saved_map_mode = 6;  // the map is off in drag (0x4b55b0)
    hud::HudModel model(*p, settings);
    const hud::HudScreen& screen = model.screen();
    hud::HudState s;
    s.drag = true;
    s.racers = 4;
    const char* const parts[] = {"track_map_line", "TrackMapStart", "TrackMapFinish"};
    constexpr float kHalfScreen = 320.0f;

    model.update(s, 1.0f / 60.0f);
    check(!GameOptions{}.drag_track_line && !model.track_line_shown() && !(model.mask().lo & 1), "off by default");
    for (const char* name : parts)
        check(screen.world(screen.find(name)).origin_x > kHalfScreen, std::string(name) + " right of the screen");

    GameOptions on;
    on.drag_track_line = true;
    model.set_options(on);
    model.update(s, 1.0f / 60.0f);
    check(model.track_line_shown() && (model.mask().lo & 1), "on: the line and its cars are drawn");
    for (const char* name : parts)
        check(screen.world(screen.find(name)).origin_x < kHalfScreen - 30.0f, std::string(name) + " on the screen");
    check((screen.color(screen.find("track_map_line")) >> 24) != 0, "the line can be seen");

    const GameOptions off;
    model.set_options(off);
    check(screen.world(screen.find("track_map_line")).origin_x > kHalfScreen, "off again: back to its place");
}

NFSU_TEST(drag_track_line_cars) {
    hud::TrackMapView view({}, 1, 600, 300, 64, 64);
    view.set_line(590);
    hud::HudState s;
    s.cars.resize(3);
    s.cars[0].human = true;
    s.cars[1].progress = 0.5f;
    s.cars[2].progress = 1.2f;  // rolls on behind the finish
    const std::vector<hud::MapIcon> icons = view.icons(s);
    check(icons.size() == 3 && view.map_polygon(s).empty(), "a marker per car, no map");
    if (icons.size() != 3) return;
    const auto middle = [](const hud::MapIcon& icon) {
        hud::MapVertex m = icon.poly[0];
        m.x = (icon.poly[0].x + icon.poly[2].x) * 0.5f;
        m.y = (icon.poly[0].y + icon.poly[2].y) * 0.5f;
        return m;
    };
    check(middle(icons[0]).y == 364 && middle(icons[1]).y == 300 && middle(icons[2]).y == 236,
          "start at the bottom, finish at the top");
    check(middle(icons[0]).x < 590 && middle(icons[1]).x > 590, "the player left of the line, the others right of it");
}
