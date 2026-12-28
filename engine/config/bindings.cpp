#include "config/bindings.h"

#include "platform/os.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <vector>

namespace nfsu {
namespace {

struct NamedKey {
    int vk;
    const char* name;
};

// Namen ohne ',', ';' und '#' (Trenner und Kommentarzeichen der ini). Buchstaben, Ziffern und F-Tasten entstehen
// aus dem Code.
constexpr NamedKey kNames[] = {
    {VK_UP, "Up"},
    {VK_DOWN, "Down"},
    {VK_LEFT, "Left"},
    {VK_RIGHT, "Right"},
    {VK_INSERT, "Insert"},
    {VK_DELETE, "Delete"},
    {VK_HOME, "Home"},
    {VK_END, "End"},
    {VK_PRIOR, "Page Up"},
    {VK_NEXT, "Page Down"},
    {VK_SHIFT, "Shift"},  // Window trennt links und rechts nicht
    {VK_CONTROL, "Ctrl"},
    {VK_SPACE, "Space"},
    {VK_RETURN, "Enter"},
    {VK_ESCAPE, "Escape"},
    {VK_TAB, "Tab"},
    {VK_CAPITAL, "Caps Lock"},
    {VK_MULTIPLY, "Num *"},
    {VK_ADD, "Num +"},
    {VK_SUBTRACT, "Num -"},
    {VK_DECIMAL, "Num ."},
    {VK_DIVIDE, "Num /"},
    {VK_OEM_1, "Semicolon"},
    {VK_OEM_PLUS, "Plus"},
    {VK_OEM_COMMA, "Comma"},
    {VK_OEM_MINUS, "Minus"},
    {VK_OEM_PERIOD, "Period"},
    {VK_OEM_2, "Slash"},
    {VK_OEM_3, "Tilde"},
    {VK_OEM_4, "Left Bracket"},
    {VK_OEM_5, "Backslash"},
    {VK_OEM_6, "Right Bracket"},
    {VK_OEM_7, "Quote"},
};

constexpr const char* kAxisNames[6] = {"X", "Y", "Z", "RX", "RY", "RZ"};
constexpr const char* kPovNames[4] = {"Up", "Right", "Down", "Left"};

bool same_text(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
               return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
           });
}

std::string trimmed(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return {};
    return s.substr(a, s.find_last_not_of(" \t\r\n") - a + 1);
}

ControlBindings make_defaults() {
    ControlBindings b;
    auto set = [&](GameAction a, int first, int second, JoyInput::Kind kind = JoyInput::Kind::None, int index = 0) {
        b[a] = ActionBinding{{first, second}, JoyInput{kind, index}};
    };
    using Kind = JoyInput::Kind;
    // Tastatur: Tabelle 0x702c98 (Zeile: uAppData, DIK). Joystick: X lenkt, Y nach vorn Gas, nach hinten Bremse.
    set(GameAction::Throttle, VK_UP, VK_NUMPAD8, Kind::AxisMinus, 1);  // DIK 0xc8, 0x48
    set(GameAction::Brake, VK_DOWN, VK_NUMPAD5, Kind::AxisPlus, 1);    // 0xd0, 0x4c
    set(GameAction::Left, VK_LEFT, VK_NUMPAD4, Kind::AxisMinus, 0);    // 0xcb, 0x4b
    set(GameAction::Right, VK_RIGHT, VK_NUMPAD6, Kind::AxisPlus, 0);   // 0xcd, 0x4d
    set(GameAction::ShiftUp, VK_INSERT, 'A', Kind::Button, 3);         // 0xd2, 0x1e
    set(GameAction::ShiftDown, VK_DELETE, 'Z', Kind::Button, 2);       // 0xd3, 0x2c
    set(GameAction::Handbrake, VK_SHIFT, 0, Kind::Button, 1);          // 0x36 rechts, 0x2a links
    set(GameAction::Nitrous, VK_SPACE, 'N', Kind::Button, 0);          // 0x39, 0x31
    set(GameAction::Hud, 'Q', '5');                                    // 0x10, 0x06
    set(GameAction::Camera, 'C', VK_RETURN, Kind::Button, 5);          // 0x2e, 0x1c
    set(GameAction::LookBack, 'B', VK_CONTROL, Kind::Button, 4);       // 0x30, 0x9d
    set(GameAction::Pause, VK_ESCAPE, 'P');                            // 0x01, 0x19
    set(GameAction::Respot, 'R', VK_HOME, Kind::Button, 6);            // 0x13, 0xc7
    set(GameAction::Clutch, 'X', 0);                                   // own choice
    return b;
}

ControlBindings make_second_defaults() {
    ControlBindings b = make_defaults();
    for (ActionBinding& a : b.action) a.keys = {};
    const auto set = [&](GameAction a, int key) { b[a].keys[0] = key; };
    set(GameAction::Throttle, 'W');
    set(GameAction::Brake, 'S');
    set(GameAction::Left, 'A');
    set(GameAction::Right, 'D');
    set(GameAction::Handbrake, 'G');
    set(GameAction::Nitrous, 'F');
    set(GameAction::ShiftUp, 'E');
    set(GameAction::ShiftDown, 'Q');
    set(GameAction::Camera, 'V');
    set(GameAction::LookBack, 'X');
    set(GameAction::Respot, 'T');
    return b;
}

}  // namespace

const ControlBindings& default_bindings() {
    static const ControlBindings defaults = make_defaults();
    return defaults;
}

const ControlBindings& default_second_bindings() {
    static const ControlBindings defaults = make_second_defaults();
    return defaults;
}

void ControlBindings::bind_key(GameAction a, int slot, int virtual_key) {
    if (virtual_key != 0)
        for (ActionBinding& b : action)
            for (int& k : b.keys)
                if (k == virtual_key) k = 0;
    (*this)[a].keys[slot != 0 ? 1 : 0] = virtual_key;
}

void ControlBindings::bind_joy(GameAction a, const JoyInput& input) {
    if (input)
        for (ActionBinding& b : action)
            if (b.joy == input) b.joy = JoyInput{};
    (*this)[a].joy = input;
}

bool is_bindable_key(int vk) {
    if (vk <= 0 || vk > 0xfe) return false;
    switch (vk) {
        case VK_LBUTTON:
        case VK_RBUTTON:
        case VK_CANCEL:
        case VK_MBUTTON:
        case VK_XBUTTON1:
        case VK_XBUTTON2:
        case VK_BACK:
        case VK_MENU:
        case VK_LMENU:
        case VK_RMENU:
        case VK_LWIN:
        case VK_RWIN:
        case VK_APPS:
            return false;
        default:
            return true;
    }
}

std::string key_name(int vk) {
    if (vk == 0) return "None";
    if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) return std::string(1, char(vk));
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    if (vk >= VK_F1 && vk <= VK_F24) return "F" + std::to_string(vk - VK_F1 + 1);
    for (const NamedKey& k : kNames)
        if (k.vk == vk) return k.name;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "Key %d", vk);
    return buf;
}

int parse_key_name(const std::string& text) {
    const std::string name = trimmed(text);
    for (int vk = 1; vk <= 0xfe; ++vk)
        if (same_text(name, key_name(vk))) return vk;
    return 0;
}

std::string joy_name(const JoyInput& j) {
    switch (j.kind) {
        case JoyInput::Kind::Button:
            return "Joy " + std::to_string(j.index + 1);
        case JoyInput::Kind::AxisPlus:
        case JoyInput::Kind::AxisMinus:
            return std::string("Joy ") + kAxisNames[j.index % 6] + (j.kind == JoyInput::Kind::AxisPlus ? "+" : "-");
        case JoyInput::Kind::Pov:
            return std::string("POV ") + kPovNames[j.index % 4];
        default:
            return "None";
    }
}

JoyInput parse_joy_name(const std::string& text) {
    const std::string name = trimmed(text);
    for (int i = 0; i < 32; ++i)
        if (same_text(name, joy_name({JoyInput::Kind::Button, i}))) return {JoyInput::Kind::Button, i};
    for (int i = 0; i < 6; ++i)
        for (const JoyInput::Kind k : {JoyInput::Kind::AxisPlus, JoyInput::Kind::AxisMinus})
            if (same_text(name, joy_name({k, i}))) return {k, i};
    for (int i = 0; i < 4; ++i)
        if (same_text(name, joy_name({JoyInput::Kind::Pov, i}))) return {JoyInput::Kind::Pov, i};
    return {};
}

std::string format_binding(const ActionBinding& b) {
    return key_name(b.keys[0]) + ", " + key_name(b.keys[1]) + ", " + joy_name(b.joy);
}

bool parse_binding(const std::string& text, ActionBinding& out) {
    ActionBinding b;
    size_t keys = 0;
    std::istringstream in(text);
    std::string part;
    while (std::getline(in, part, ',')) {
        const std::string name = trimmed(part);
        if (name.empty()) continue;
        if (same_text(name, "None")) {
            if (keys < b.keys.size()) ++keys;  // freier Platz; ein "None" an dritter Stelle ist der Joystick
            continue;
        }
        if (const JoyInput j = parse_joy_name(name)) {
            if (b.joy) return false;
            b.joy = j;
            continue;
        }
        const int vk = parse_key_name(name);
        if (vk == 0 || keys >= b.keys.size() || !is_bindable_key(vk)) return false;
        b.keys[keys++] = vk;
    }
    out = b;
    return true;
}

}  // namespace nfsu
