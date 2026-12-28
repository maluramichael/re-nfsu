// Controller Setup of the options (PC_keyboard_config.fng, PC_joypad_config.fng): shows and changes the key bindings.
// The other pages of OptionsScreens are in options_screens.cpp.
#include <cmath>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/options_screens.h"

namespace nfsu::frontend {
namespace {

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
constexpr int kSecondSetupRow = 2;  // of the list CONTROLLER (OptionsScreens::rows)
constexpr int kControlCount = int(sizeof(kControlRows) / sizeof(kControlRows[0]));

void start(PackagePlayer& player, const char* object, const char* script) {
    const int o = find_named(player, object);
    if (o >= 0) player.run_script(o, feng_hash(script));
}

}  // namespace

void OptionsScreens::setup_controls(PackagePlayer& player) const {
    for (const char* n : {"Hud_key_", "device", "shadow_tab_04", "shadow_tab_05", "shadow_tab_06"})
        hide_prefixed(player, n);
    for (const char* n : {"keyboard_text", "joypad_text", "wheel_text"}) start(player, n, "idle");
    start(player, joypad_ ? "joypad_text" : "keyboard_text", "pressed");
    // Lenkräder nutzen dieselbe Belegung wie Joypads, der Reiter ist deshalb ohne Funktion.
    start(player, "wheel_text", "Disabled");
    start(player, "Description", "FadeIn");
}

ControlBindings& OptionsScreens::bindings() {
    GameOptions& o = settings().options;
    return second_player_ ? o.second_bindings : o.bindings;
}

// Key or input of one cell of a row; column 1 is the second key, which only the keyboard has.
void OptionsScreens::show_binding(PackagePlayer& player, int row, int column) {
    const ControlRow& control = kControlRows[row];
    const int o = find_named(player, std::string(control.name) + (column == 0 ? "_map" : "_map_2"));
    if (o < 0) return;
    const ActionBinding& a = bindings()[control.action];
    const bool here = row == row_ && column == (joypad_ ? 0 : column_);
    std::string value = joypad_ ? joy_name(a.joy) : key_name(a.keys[column]);
    if (value == "None") value = "-";
    if (here && capturing_) value = "...";
    player.set_visible(o, !joypad_ || column == 0);
    player.set_text(o, widen(value));
    player.send(o, here ? message::Highlight : message::Unhighlight);
}

std::string OptionsScreens::controls_hint() const {
    if (row_ < 0) return "Left/Right: keyboard or joypad";
    if (!capturing_) return "Enter: change   Z: defaults   Backspace: back";
    return joypad_ ? "Press a button or move an axis. Escape cancels." : "Press a key. Escape cancels.";
}

void OptionsScreens::show_controls(PackagePlayer& player) {
    for (int i = 0; i < kControlCount; ++i) {
        const int label = find_named(player, std::string(kControlRows[i].name) + "_text");
        if (label >= 0) player.send(label, i == row_ ? message::Highlight : message::Unhighlight);
        for (int column = 0; column < 2; ++column) show_binding(player, i, column);
    }
    if (joypad_)  // eine Spalte: die Überschrift "Secondary" fällt weg
        for (size_t i = 0; i < player.object_count(); ++i)
            if (player.package().objects[i].label_hash == 3110323385u) player.set_visible(int(i), false);
    set_named_text(player, "Description", (second_player_ ? "Player 2. " : "") + controls_hint());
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
            row_ = (row_ + 1 + (key == MenuKey::Up ? kControlCount : 1)) % (kControlCount + 1) - 1;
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
            row_ = second_player_ ? kSecondSetupRow : 0;
            return Screen::OptionsList;
        case MenuKey::Customize: {
            changes_.save = true;
            ControlBindings& b = bindings();
            const ControlBindings& defaults = second_player_ ? default_second_bindings() : default_bindings();
            for (size_t i = 0; i < kGameActionCount; ++i) {
                if (joypad_)
                    b.action[i].joy = defaults.action[i].joy;
                else
                    b.action[i].keys = defaults.action[i].keys;
            }
            if (!joypad_) free_menu_keys(settings().options);  // it can sit on a default key of the car
            break;
        }
        case MenuKey::Delete:
        case MenuKey::Quit:
        case MenuKey::Tutorial:
            break;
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
    if (is_menu_key(settings().options, virtual_key)) return;  // keeps waiting for another key
    bindings().bind_key(kControlRows[row_].action, column_, virtual_key);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::capture_joy(const JoyInput& input, PackagePlayer& player) {
    if (!capturing_ || !joypad_ || row_ < 0 || !input) return;
    bindings().bind_joy(kControlRows[row_].action, input);
    changes_.save = true;
    capturing_ = false;
    show_controls(player);
}

void OptionsScreens::cancel_capture(PackagePlayer& player) {
    capturing_ = false;
    show_controls(player);
}

// The texts of the keys can be as short as "-", so each has a field as high as the row pitch (20) around its place.
std::optional<MenuKey> OptionsScreens::point_controls(const MenuMouse& mouse, PackagePlayer& player) {
    if (capturing_) return std::nullopt;
    if (mouse.over(player, joypad_ ? "keyboard_text" : "joypad_text")) {
        if (!mouse.clicked()) return std::nullopt;
        row_ = -1;
        return MenuKey::Right;
    }
    for (int i = 0; i < kControlCount; ++i) {
        const std::string name = kControlRows[i].name;
        const int first = find_named(player, name + "_map"), second = find_named(player, name + "_map_2");
        if (first < 0 || second < 0) continue;
        const WorldTransform a = player.world(first), b = player.world(second);
        const float x = mouse.pointer().x, middle = (a.origin_x + b.origin_x) * 0.5f, half = middle - a.origin_x;
        if (std::fabs(mouse.pointer().y - a.origin_y) > 10 || x < -300 || x > b.origin_x + half) continue;
        const int column = !joypad_ && x > middle ? 1 : 0;
        if (i != row_ || column != column_) {
            row_ = i;
            column_ = column;
            show_controls(player);
        }
        return mouse.clicked() ? std::optional(MenuKey::Accept) : std::nullopt;
    }
    return std::nullopt;
}

}  // namespace nfsu::frontend
