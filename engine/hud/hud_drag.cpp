// Drag-Teile der Rennanzeige über drag_HUD_test.fng: HudTachDrag (0x4a3f00 / 0x4a4a50) mit Schaltlicht und
// Schaltmeldung, HudEngineHeat (0x4a5860 / 0x4a5b60). Tacho, Platz, Nitro und Countdown teilt sich der Drag mit dem
// Einzelrennen (hud_model.cpp). Spezifikation: docs/module-drag.md Abschnitt HUD.
#include <algorithm>
#include <string>

#include "hud/hud_formulas.h"
#include "hud/hud_model.h"
#include "physics/drag_shift.h"

namespace nfsu::hud {
namespace {

// 0x4a4a50: Farben des Schaltlichts. Grün und Rot aus dem Code, Blau und die Grundfarbe sind gewählt (das Spiel
// mischt sie aus Werten des Pakets).
constexpr uint32_t kLightColor[4] = {0xff404040, 0xff0080ff, 0xff00ff00, 0xff800000};
constexpr const char* kLightScript[4] = {nullptr, "PulseBlue", "PulseGreen", "PulseRed"};
// Bogen der Zifferblätter 3RDPERSONDRAG_<n>LINES um den Drehpunkt der Nadel: 0 unten, letzte Ziffer oben (an den
// Bildern abgemessen; das Spiel nimmt die Winkel aus 0x4a57d0, deren Quelle offen ist).
constexpr float kNeedleHalfArc = 45.0f;
constexpr float kTrackLineShiftX = -235.0f, kTrackLineShiftY = 90.0f;
constexpr float kTrackLineWidth = 3.0f, kTrackLineHeight = 128.0f;
constexpr float kTrackLineCentre = 19.0f;  // from its place in the package to the middle of Start and Finish

}  // namespace

void HudModel::build_drag() {
    for (const char* n : {"gear_fill", "speed_backing", "track_map_line"}) reg(tach_, n);
    shift_back_ = screen_.find("Shift_light_back");
    shift_message_ = reg(tach_, "ShiftMessage");
    heat_.mask_lo = 0x20000000;
    reg(heat_, "heat_fill");
    reg(heat_, "heat_lines");
    for (int i = 0; i < 8; ++i) heat_bars_[i] = reg(heat_, ("heat_" + std::to_string(i + 1)).c_str());
    overheat_icon_ = reg(heat_, "konopaoverheat(119)");
    screen_.use_pivot(needle_);
    place_track_line();
}

// The package has a line of the track with Start and Finish. The original never shows it: it lies about 200 units right
// of the screen, the line has alpha 0 and its picture is not in the files. The option brings it in below the style
// points, with a plain thin line (own place and look).
void HudModel::place_track_line() {
    const bool on = settings_.drag_track_line;
    const int line = screen_.find("track_map_line");
    if (line < 0) return;
    for (const int o : {screen_.package().objects[size_t(line)].parent, screen_.find("track_map_placeholder")})
        screen_.set_shift(o, on ? kTrackLineShiftX : 0.0f, on ? kTrackLineShiftY : 0.0f);
    if (!on) {
        screen_.set_color(line, 0x00ffffff);
        return;
    }
    screen_.set_color(line, 0xc0ffffff);
    screen_.set_size(line, kTrackLineWidth, kTrackLineHeight);
    screen_.set_shift(line, kTrackLineCentre, 0);
}

float drag_needle_degrees(float rpm, float max_rpm) {
    // Letzte Ziffer des Zifferblatts nach den Schwellen von tach_faces: 7, 8, 9 oder 10 (mal 1000).
    const float top = max_rpm >= 9500.0f   ? 10000.0f
                      : max_rpm >= 8500.0f ? 9000.0f
                      : max_rpm < 7500.0f  ? 7000.0f
                                           : 8000.0f;
    return -kNeedleHalfArc + 2.0f * kNeedleHalfArc * std::clamp(rpm / top, 0.0f, 1.0f);
}

void HudModel::update_drag(const HudState& s) {
    screen_.set_rotation_z(needle_, drag_needle_degrees(s.rpm, s.max_rpm));  // statt der runden Skala (update_tach)
    // Schaltlicht: sichtbar ab u - 0.95 W, Farbe und Puls nach drag::shift_light.
    const bool has = s.shift_up_rpm > 0 && s.shift_window > 0 && s.gear >= 0 && !s.shift_pending;
    const bool lit = has && drag::shift_light_visible(s.rpm, s.shift_up_rpm, s.shift_window);
    screen_.set_visible(shift_light_, lit);
    const int state = lit ? int(drag::shift_light(s.rpm, s.shift_up_rpm, s.shift_window)) : 0;
    if (state != shift_light_state_) {
        shift_light_state_ = state;
        screen_.set_color(shift_light_, kLightColor[state]);
        if (kLightScript[state]) screen_.run_script(shift_light_, kLightScript[state]);
    }
    screen_.set_visible(shift_back_, true);

    // Überdrehen: "Blink" auf dem roten Bereich.
    if (s.over_rev != over_rev_shown_) {
        over_rev_shown_ = s.over_rev;
        screen_.run_script(redline_, s.over_rev ? "Blink" : "Init");
    }

    // Schaltmeldung: Skript "ZoomIn", danach unsichtbar.
    if (s.shift_message_count != shift_message_seen_) {
        shift_message_seen_ = s.shift_message_count;
        screen_.set_label(shift_message_, s.shift_message);
        screen_.set_visible(shift_message_, true);
        screen_.run_script(shift_message_, "ZoomIn");
    } else if (!screen_.script_running(shift_message_, "ZoomIn")) {
        screen_.set_visible(shift_message_, false);
    }

    // Motorhitze: n = h * 8 Balken, über vier blinkt das Symbol.
    const int bars = std::clamp(int(s.engine_heat * 8.0f), 0, 8);
    for (int i = 0; i < 8; ++i) screen_.set_visible(heat_bars_[i], i < bars);
    screen_.set_visible(overheat_icon_, bars > 4);
    if (bars > 4 && !overheat_blinking_) screen_.run_script(overheat_icon_, "Blink");
    overheat_blinking_ = bars > 4;
}

}  // namespace nfsu::hud
