#include "frontend/options_screens.h"

#include <algorithm>
#include <array>
#include <cstdio>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

// Die neun Knöpfe der Rubrikenwahl von oben nach unten mit ihrer Beschreibung (GetBlurbHashFromName 0x4d44d0) und
// der Rubrik (OptionsSelectorScreen::NotificationMessage 0x4d4610). EA Trax, Speichern/Laden, Credits und Trailer
// gibt es noch nicht.
struct Entry {
    const char* object;
    uint32_t blurb;
    int category;  // OptionsCategory oder -1
};
constexpr Entry kEntries[] = {
    {"Audio", 0xbcbd65a2, int(OptionsCategory::Audio)},
    {"Camera", 0x57af6019, int(OptionsCategory::Camera)},
    {"Car", 0xf7015f66, int(OptionsCategory::Car)},
    {"Controller", 0x3105a734, int(OptionsCategory::Controller)},
    {"Display", 0xadb16706, int(OptionsCategory::Display)},
    {"EATrax", 0x5c5dbd35, -1},
    {"SavingOptions", 0xda207fff, -1},
    {"Credits", 0x74b1a1fe, -1},
    {"GameTrailers", 0xb24c4236, -1},
};
constexpr int kEntryCount = int(sizeof(kEntries) / sizeof(kEntries[0]));
constexpr int kRowSlots = 10;  // OptionName_1..10 in MU_Options_PC

// Zeilen der Belegung in der Reihenfolge des Pakets (Objekte <name>_text, <name>_map, <name>_map_2).
struct ControlRow {
    const char* name;
    GameAction action;
};
constexpr ControlRow kControlRows[] = {
    {"Steering_L", GameAction::Left},   {"Steering_R", GameAction::Right},     {"Throttle", GameAction::Throttle},
    {"Brake", GameAction::Brake},       {"Ebrake", GameAction::Handbrake},     {"Nitro", GameAction::Nitrous},
    {"Shift_up", GameAction::ShiftUp},  {"Shift_down", GameAction::ShiftDown}, {"Lookback", GameAction::LookBack},
    {"Cam_change", GameAction::Camera}, {"Reset", GameAction::Respot},         {"Pause", GameAction::Pause},
};
constexpr int kControlCount = int(sizeof(kControlRows) / sizeof(kControlRows[0]));

// Die fünf Auflösungen aus PC_graphics.fng (Res_01..05), dazu drei heutige.
constexpr int kSizes[][2] = {{640, 480},   {800, 600},  {1024, 768},  {1280, 960},
                             {1280, 1024}, {1600, 900}, {1600, 1200}, {1920, 1080}};
constexpr int kSizeCount = int(sizeof(kSizes) / sizeof(kSizes[0]));

std::u16string text(const LanguageTable& language, uint32_t hash) {
    const std::u16string* s = language.find(hash);
    return s ? *s : std::u16string();
}

std::string numbered(const char* pattern, int n) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), pattern, n);
    return buf;
}

int step_in(int value, int step, int count) {
    return ((value + step) % count + count) % count;
}

void run(PackagePlayer& p, int object, const char* script_name) {
    if (object >= 0) p.run_script(object, feng_hash(script_name));
}

}  // namespace

void OptionsScreens::reset() {
    selected_ = 0;
    row_ = 0;
    capturing_ = false;
}

std::optional<uint32_t> OptionsScreens::take_dialog() {
    std::optional<uint32_t> d;
    d.swap(dialog_);
    return d;
}

OptionsChanges OptionsScreens::take_changes() {
    const OptionsChanges c = changes_;
    changes_ = {};
    return c;
}

const char* OptionsScreens::package(Screen screen) const {
    if (screen == Screen::Options) return "MU_OptionsSelector_PC.fng";
    if (screen == Screen::OptionsList) return "MU_Options_PC.fng";
    return joypad_ ? "PC_joypad_config.fng" : "PC_keyboard_config.fng";
}

void OptionsScreens::setup(Screen screen, PackagePlayer& player, const LanguageTable& language) {
    if (screen == Screen::Options)
        setup_selector(player);
    else if (screen == Screen::OptionsList)
        setup_list(player, language);
    else
        setup_controls(player), show_controls(player);
}

std::optional<Screen> OptionsScreens::press(Screen screen, MenuKey key, PackagePlayer& player,
                                            const LanguageTable& language) {
    if (screen == Screen::Options) return press_selector(key, player);
    if (screen == Screen::OptionsList) return press_list(key, player, language);
    return press_controls(key, player);
}

// ---- Rubrikenwahl ----

void OptionsScreens::setup_selector(PackagePlayer& player) {
    for (const Entry& e : kEntries) run(player, find_named(player, e.object), "Idle");
    for (const char* n : {"HelpIcon", "font_arial"}) hide_prefixed(player, n);
    const Entry& e = kEntries[selected_];
    player.set_focus(find_named(player, e.object));
    run(player, find_named(player, numbered("Highlight%02d", selected_ + 1)), "HighLight");
    const int description = find_named(player, "Description");
    if (description >= 0) player.set_label(description, e.blurb);
    run(player, description, "FadeIn");
}

std::optional<Screen> OptionsScreens::press_selector(MenuKey key, PackagePlayer& player) {
    if (key == MenuKey::Up || key == MenuKey::Down) {
        run(player, find_named(player, numbered("Highlight%02d", selected_ + 1)), "UnHighLight");
        selected_ = step_in(selected_, key == MenuKey::Up ? -1 : 1, kEntryCount);
        setup_selector(player);
    } else if (key == MenuKey::Accept) {
        if (kEntries[selected_].category < 0) {
            dialog_ = kFeatureDisabledText;
        } else {
            category_ = OptionsCategory(kEntries[selected_].category);
            row_ = 0;
            return Screen::OptionsList;
        }
    } else if (key == MenuKey::Back) {
        return Screen::MainMenu;
    }
    return std::nullopt;
}

// ---- Einstellungsliste ----

std::vector<OptionsScreens::Row> OptionsScreens::rows(const LanguageTable& language) const {
    const Settings& s = settings();
    const GameOptions& o = s.options;
    const std::u16string on = text(language, 0x63c), off = text(language, 0xccfa);
    auto choice = [&](uint32_t label, const std::u16string& value) {
        return Row{text(language, label), value, Kind::Choice, 0, true};
    };
    auto missing = [&](uint32_t label, const std::u16string& value, Kind kind) {
        return Row{text(language, label), value, kind, 0, false};
    };
    std::vector<Row> r;
    switch (category_) {
        case OptionsCategory::Audio: {
            // Volume, Speech and Movie, Music, Sound Effects, Car, Tire (0x4cf570..0x4cf7a0).
            const uint32_t labels[kVolumeCount] = {0xd677fcf8, 0x13b655c5, 0x1283f74e,
                                                   0x3d5027d5, 0xf4795683, 0x9a03c0a1};
            for (size_t i = 0; i < kVolumeCount; ++i)
                r.push_back({text(language, labels[i]), {}, Kind::Volume, o.volume[i], true});
            break;
        }
        case OptionsCategory::Camera: {
            const uint32_t cameras[3] = {0xa618, 0x029248f5, 0xf7a348fa};  // Far, Close, Bumper Cam
            r.push_back(choice(0xcadb45d2, text(language, cameras[o.drive_camera % 3])));
            r.push_back({text(language, 0xee3ea0d4), {}, Kind::Knob, o.jump_camera, true});
            break;
        }
        case OptionsCategory::Car:
            r.push_back(choice(0x30003d27, text(language, o.manual_transmission ? 0x1b3a2485 : 0x61cb0720)));
            r.push_back(missing(0x15aa8262, off, Kind::Choice));  // Stability Control: die Physik hat keine
            break;
        case OptionsCategory::Controller:
            r.push_back({text(language, 0xb1ee5266), {}, Kind::Action, 0, true});  // Controller Setup
            r.push_back(missing(0xc4de788b, off, Kind::Choice));                   // Vibration
            break;
        case OptionsCategory::Display:
            r.push_back(
                choice(0xd67d2086, o.track_map == TrackMapMode::Off
                                       ? off
                                       : text(language, o.track_map == TrackMapMode::TwoD ? 0xeaf13f17 : 0x496817d5)));
            r.push_back(choice(0x51735c50, text(language, o.speed_in_mph ? 0x8569ab44 : 0x8569a25f)));
            r.push_back(missing(0x16175623, {}, Kind::Action));                    // Setup Player HUD
            r.push_back({text(language, 0x3b35ff73), {}, Kind::Action, 0, true});  // Configure Graphics Card
            r.push_back(missing(0xa9877c52, off, Kind::Choice));                   // Leader Board
            break;
        case OptionsCategory::Graphics: {
            const DisplaySettings& d = s.display;
            auto own = [&](const char* label, const std::u16string& value) {
                return Row{widen(label), value, Kind::Choice, 0, true};
            };
            r.push_back(own("Window Mode:", widen(d.mode == WindowMode::Borderless  ? "Borderless"
                                                  : d.mode == WindowMode::Exclusive ? "Fullscreen"
                                                                                    : "Window")));
            r.push_back(
                own("Resolution:", widen(d.width > 0 ? std::to_string(d.width) + " x " + std::to_string(d.height)
                                                     : std::string("Automatic"))));
            r.push_back(own("Integer Scaling:", d.integer_scale ? on : off));
            r.push_back(own("Borders:", widen(d.blur_borders ? "Blur" : "Black")));
            break;
        }
    }
    return r;
}

void OptionsScreens::change(int step) {
    changes_.save = true;
    Settings& s = settings();
    GameOptions& o = s.options;
    switch (category_) {
        case OptionsCategory::Audio: {
            int& v = o.volume[size_t(row_)];
            v = std::clamp(v + step, 0, kVolumeSteps);
            changes_.audio = true;
            break;
        }
        case OptionsCategory::Camera:
            if (row_ == 0) {
                o.drive_camera = step_in(o.drive_camera, step, 3);
            } else {
                // Stufen 0, 64, 128, 192, 255 (Schritt 64, oben abgeschnitten).
                const int stage = std::clamp((o.jump_camera + kJumpCameraStep / 2) / kJumpCameraStep + step, 0, 4);
                o.jump_camera = (std::min)(stage * kJumpCameraStep, kJumpCameraMax);
            }
            break;
        case OptionsCategory::Car:
            o.manual_transmission = !o.manual_transmission;
            break;
        case OptionsCategory::Display:
            if (row_ == 0) {
                // Rechts: 3-D, Off, 2-D (0x4d0760).
                const TrackMapMode order[3] = {TrackMapMode::ThreeD, TrackMapMode::Off, TrackMapMode::TwoD};
                const int i = int(std::find(order, order + 3, o.track_map) - order) % 3;
                o.track_map = order[step_in(i, step, 3)];
            } else {
                o.speed_in_mph = !o.speed_in_mph;
            }
            break;
        case OptionsCategory::Graphics: {
            DisplaySettings& d = s.display;
            if (row_ == 0) {
                const WindowMode modes[3] = {WindowMode::Windowed, WindowMode::Borderless, WindowMode::Exclusive};
                const int i = int(std::find(modes, modes + 3, d.mode) - modes) % 3;
                d.mode = modes[step_in(i, step, 3)];
                if (d.mode != WindowMode::Windowed) d.fullscreen = d.mode;
            } else if (row_ == 1) {
                int i = 0;
                for (int k = 0; k < kSizeCount; ++k)
                    if (kSizes[k][0] == d.width && kSizes[k][1] == d.height) i = k;
                i = step_in(i, step, kSizeCount);
                d.width = kSizes[i][0];
                d.height = kSizes[i][1];
            } else if (row_ == 2) {
                d.integer_scale = !d.integer_scale;
            } else {
                d.blur_borders = !d.blur_borders;
            }
            break;
        }
        case OptionsCategory::Controller:
            break;
    }
}

void OptionsScreens::setup_list(PackagePlayer& player, const LanguageTable& language) {
    // OptionsMenu::Setup 0x4d0b70 blendet erst alle zehn Zeilen aus, jede Rubrik zeigt dann ihre.
    for (int n = 1; n <= kRowSlots; ++n) {
        for (const char* p : {"OptionName_%d", "OptionNametext_%d", "OptionData_%d", "LeftArrow_%d", "RightArrow_%d",
                              "option_buttonL_%02d", "option_buttonR_%02d", "minus_%02d", "plus_%02d", "SliderBase_%d",
                              "Slider_%d", "VolSlider_Group_%d", "VolSliderBase_%d"})
            show_named(player, numbered(p, n), false);
        for (int k = 1; k <= kVolumeSteps; ++k)
            show_named(player, "VolSlider_" + std::to_string(n) + "_" + std::to_string(k), false);
    }
    // Fußzeile mit Tastensymbolen der Konsole.
    for (const char* n : {"HelpIcon", "help", "OptionsIcon"}) show_named(player, n, false);
    for (size_t i = 0; i < player.object_count(); ++i)
        if (player.package().objects[i].label_hash == 1334274927u) player.set_visible(int(i), false);  // "Accept"
    static const uint32_t titles[] = {0x0cc8d672, 0xa928eae9, 1826249782u, 0x66e81a04, 777800662u, 2429576738u};
    const int title = find_named(player, "MenuTitle");
    if (title >= 0) player.set_label(title, titles[int(category_)]);

    const std::vector<Row> list = rows(language);
    row_ = std::clamp(row_, 0, int(list.size()) - 1);
    for (int i = 0; i < int(list.size()); ++i) {
        const int n = i + 1;
        const Row& row = list[size_t(i)];
        const int button = find_named(player, numbered("OptionName_%d", n));
        show_named(player, numbered("OptionName_%d", n), true);
        if (button >= 0) player.set_enabled(button, true);
        show_named(player, numbered("OptionNametext_%d", n), true);
        if (row.kind == Kind::Volume) {
            for (const char* p : {"VolSlider_Group_%d", "VolSliderBase_%d", "minus_%02d", "plus_%02d"})
                show_named(player, numbered(p, n), true);
        } else if (row.kind == Kind::Choice) {
            for (const char* p : {"OptionData_%d", "LeftArrow_%d", "RightArrow_%d"})
                show_named(player, numbered(p, n), true);
        } else if (row.kind == Kind::Knob) {
            // Der Regler der Sprungkamera ist SliderBase_1/Slider_1, er steht in der zweiten Zeile.
            for (const char* name : {"SliderBase_1", "Slider_1"}) show_named(player, name, true);
        }
        if (!row.available)
            for (const char* p : {"OptionNametext_%d", "OptionData_%d"})
                player.set_inactive(find_named(player, numbered(p, n)));
    }
    show_list(player, language);
    focus_row(player, row_);
}

void OptionsScreens::show_list(PackagePlayer& player, const LanguageTable& language) {
    const std::vector<Row> list = rows(language);
    for (int i = 0; i < int(list.size()); ++i) {
        const int n = i + 1;
        const Row& row = list[size_t(i)];
        set_named_text(player, numbered("OptionNametext_%d", n), row.label);
        set_named_text(player, numbered("OptionData_%d", n), row.value);
        if (row.kind == Kind::Volume) {
            for (int k = 1; k <= kVolumeSteps; ++k)
                show_named(player, "VolSlider_" + std::to_string(n) + "_" + std::to_string(k), k <= row.level);
        } else if (row.kind == Kind::Knob) {
            // Knopfmitte = linker Rand der Bahn + Anteil * Breite (Slider::Draw 0x59ee90).
            const int base = find_named(player, "SliderBase_1"), knob = find_named(player, "Slider_1");
            if (base < 0 || knob < 0) continue;
            const ObjectData& b = player.state(size_t(base)).data;
            const ObjectData& k = player.state(size_t(knob)).data;
            const float width = b.f(data_offset::Size);
            const float x = b.f(data_offset::Position) - width * 0.5f + width * float(row.level) / kJumpCameraMax;
            player.place(knob, x, b.f(data_offset::Position + 1), k.f(data_offset::Size), k.f(data_offset::Size + 1),
                         255);
        }
    }
}

// OptionName_N sind unsichtbare Knöpfe. Ihre Antworten (Art 1: Nachricht an ein anderes Objekt) bringen Balken und
// Text zum Leuchten; PackagePlayer wertet diese Art nicht selbst aus.
void OptionsScreens::focus_row(PackagePlayer& player, int row) {
    auto forward = [&](int n, uint32_t message) {
        const int button = find_named(player, numbered("OptionName_%d", n));
        if (button < 0) return;
        for (const MessageHandler& h : player.package().objects[size_t(button)].handlers) {
            if (h.message != message) continue;
            for (const Response& r : h.responses) {
                const int target = r.kind == 1 ? player.package().find_guid(r.target) : -1;
                if (target >= 0) player.send(target, r.param);
            }
        }
    };
    if (row_ != row) forward(row_ + 1, message::Unhighlight);
    row_ = row;
    player.set_focus(find_named(player, numbered("OptionName_%d", row + 1)));
    forward(row + 1, message::Highlight);
}

std::optional<Screen> OptionsScreens::press_list(MenuKey key, PackagePlayer& player, const LanguageTable& language) {
    const std::vector<Row> list = rows(language);
    if (list.empty()) return std::nullopt;
    const Row& row = list[size_t(row_)];
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            focus_row(player, step_in(row_, key == MenuKey::Up ? -1 : 1, int(list.size())));
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            if (row.kind == Kind::Action) break;
            if (!row.available) {
                dialog_ = kFeatureDisabledText;
                break;
            }
            change(key == MenuKey::Left ? -1 : 1);
            show_list(player, language);
            break;
        case MenuKey::Accept:
            if (!row.available) {
                dialog_ = kFeatureDisabledText;
            } else if (category_ == OptionsCategory::Controller && row_ == 0) {
                row_ = 0, column_ = 0, joypad_ = false;
                return Screen::OptionsControls;
            } else if (category_ == OptionsCategory::Display && row_ == 3) {
                category_ = OptionsCategory::Graphics;
                row_ = 0;
                return Screen::OptionsList;
            }
            break;
        case MenuKey::Back:
            changes_.save = true;
            if (category_ == OptionsCategory::Graphics) {
                changes_.display = true;
                category_ = OptionsCategory::Display;
                row_ = 3;
                return Screen::OptionsList;
            }
            return Screen::Options;
        case MenuKey::Customize:
            break;
    }
    return std::nullopt;
}

// ---- Tastenbelegung ----

void OptionsScreens::setup_controls(PackagePlayer& player) {
    for (const char* n : {"Hud_key_", "device", "shadow_tab_04", "shadow_tab_05", "shadow_tab_06"})
        hide_prefixed(player, n);
    for (size_t i = 0; i < player.object_count(); ++i) run(player, int(i), "APPEAR");
    for (const char* n : {"keyboard_text", "joypad_text", "wheel_text"}) run(player, find_named(player, n), "idle");
    run(player, find_named(player, joypad_ ? "joypad_text" : "keyboard_text"), "pressed");
    // Lenkräder nutzen dieselbe Belegung wie Joypads, der Reiter ist deshalb ohne Funktion.
    run(player, find_named(player, "wheel_text"), "Disabled");
    run(player, find_named(player, "Description"), "FadeIn");
}

void OptionsScreens::show_controls(PackagePlayer& player) {
    const ControlBindings& b = settings().options.bindings;
    for (int i = 0; i < kControlCount; ++i) {
        const std::string name = kControlRows[i].name;
        const ActionBinding& a = b[kControlRows[i].action];
        const bool focused = i == row_;
        const int label = find_named(player, name + "_text");
        if (label >= 0) player.send(label, focused ? message::Highlight : message::Unhighlight);
        const char* const suffix[2] = {"_map", "_map_2"};
        for (int c = 0; c < 2; ++c) {
            const int o = find_named(player, name + suffix[c]);
            if (o < 0) continue;
            const bool here = focused && (joypad_ ? c == 0 : c == column_);
            std::string value = joypad_ ? joy_name(a.joy) : key_name(a.keys[c]);
            if (value == "None") value = "-";
            if (here && capturing_) value = "...";
            player.set_visible(o, !joypad_ || c == 0);
            player.set_text(o, widen(value));
            player.send(o, here ? message::Highlight : message::Unhighlight);
        }
    }
    if (joypad_)  // eine Spalte: die Überschrift "Secondary" fällt weg
        for (size_t i = 0; i < player.object_count(); ++i)
            if (player.package().objects[i].label_hash == 3110323385u) player.set_visible(int(i), false);
    std::string hint = "Enter: change   C: defaults   Backspace: back";
    if (capturing_) hint = joypad_ ? "Press a button or move an axis. Escape cancels." : "Press a key. Escape cancels.";
    if (row_ < 0) hint = "Left/Right: keyboard or joypad";
    set_named_text(player, "Description", hint);
}

std::optional<Screen> OptionsScreens::press_controls(MenuKey key, PackagePlayer& player) {
    if (capturing_) {
        if (key == MenuKey::Back) cancel_capture(player);
        return std::nullopt;
    }
    switch (key) {
        case MenuKey::Up:
        case MenuKey::Down:
            // -1 ist die Reiterzeile über der ersten Aktion.
            row_ = step_in(row_ + 1, key == MenuKey::Up ? -1 : 1, kControlCount + 1) - 1;
            break;
        case MenuKey::Left:
        case MenuKey::Right:
            if (row_ < 0) {
                joypad_ = !joypad_;
                column_ = 0;
                return Screen::OptionsControls;
            }
            column_ = joypad_ ? 0 : 1 - column_;
            break;
        case MenuKey::Accept:
            if (row_ >= 0) capturing_ = true;
            break;
        case MenuKey::Back:
            changes_.save = true;
            category_ = OptionsCategory::Controller;
            row_ = 0;
            return Screen::OptionsList;
        case MenuKey::Customize: {
            changes_.save = true;
            ControlBindings& b = settings().options.bindings;
            for (size_t i = 0; i < kGameActionCount; ++i) {
                if (joypad_)
                    b.action[i].joy = default_bindings().action[i].joy;
                else
                    b.action[i].keys = default_bindings().action[i].keys;
            }
            break;
        }
    }
    show_controls(player);
    return std::nullopt;
}

void OptionsScreens::capture_key(int virtual_key, PackagePlayer& player) {
    if (!capturing_) return;
    if (virtual_key == 0x1b) {  // Escape
        cancel_capture(player);
        return;
    }
    if (joypad_ || row_ < 0 || !is_bindable_key(virtual_key)) return;
    settings().options.bindings.bind_key(kControlRows[row_].action, column_, virtual_key);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::capture_joy(const JoyInput& input, PackagePlayer& player) {
    if (!capturing_ || !joypad_ || row_ < 0 || !input) return;
    settings().options.bindings.bind_joy(kControlRows[row_].action, input);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::cancel_capture(PackagePlayer& player) {
    capturing_ = false;
    show_controls(player);
}

}  // namespace nfsu::frontend
