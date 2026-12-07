// Rennanzeige im Drag (hud/hud_drag.cpp) über drag_HUD_test.fng.
#include <string>

#include "check.h"
#include "hud/hud.h"
#include "hud/hud_model.h"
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
