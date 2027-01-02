#pragma once
// Menütasten aus dem Tastaturzustand (Window::key_down meldet nur gedrückt oder nicht): Flanken von Pfeilen, Enter,
// Rücktaste, C, Z, D, Q, T und Escape, dazu die Aufnahme für die Tastenbelegung. Menü (FrontEnd) und Pausemenü nutzen
// es. poll_front_end setzt für das Hauptmenü Namenseingabe und Escape (wie Zurück) darauf.
#include "platform/os.h"

#include <memory>
#include <string>

#include "frontend/menu_key.h"
#include "game/player_input.h"
#include "platform/joystick.h"

namespace nfsu::frontend {

// Namen der Menütasten in -keys.
inline bool parse_menu_key(const std::string& name, MenuKey& out) {
    if (name == "up")
        out = MenuKey::Up;
    else if (name == "down")
        out = MenuKey::Down;
    else if (name == "left")
        out = MenuKey::Left;
    else if (name == "right")
        out = MenuKey::Right;
    else if (name == "accept" || name == "enter")
        out = MenuKey::Accept;
    else if (name == "back")
        out = MenuKey::Back;
    else if (name == "customize")
        out = MenuKey::Customize;
    else if (name == "delete")
        out = MenuKey::Delete;
    else if (name == "quit")
        out = MenuKey::Quit;
    else if (name == "tutorial")
        out = MenuKey::Tutorial;
    else
        return false;
    return true;
}

// Keyboard: key_down(int) und handle() wie Window (Tests setzen eine eigene Tastatur ein).
// Target: capturing(), options().joypad_tab(), press(MenuKey), capture_key(int), capture_joy(const JoyInput&).
class MenuInput {
public:
    // Was jetzt gedrückt ist (die Taste, die den Bildschirm geöffnet hat), zählt erst nach dem Loslassen wieder.
    template <class Keyboard>
    void sync(const Keyboard& keyboard) {
        for (int i = 0; i < kKeys; ++i) keys_[i] = keyboard.key_down(kCodes[i]);
        escape_ = keyboard.key_down(VK_ESCAPE);
        escaped_ = false;
    }

    // true: dieses Bild gehörte dem Menü (Pfeil, Enter, Rücktaste, Escape oder die Belegung wartet auf eine Eingabe).
    // Die Buchstaben C, D, Q, T zählen nicht dazu: der Spieler kann sie auch auf die Pause legen.
    template <class Keyboard, class Target>
    bool poll(const Keyboard& keyboard, Target& target) {
        escaped_ = false;
        if (target.capturing()) {
            capture(keyboard, target);
            sync(keyboard);  // die aufgenommene Taste darf nicht gleich auch das Menü steuern
            return true;
        }
        capturing_ = false;
        joystick_.reset();
        bool used = false;
        for (int i = 0; i < kKeys; ++i) {
            const bool down = keyboard.key_down(kCodes[i]);
            const bool edge = down && !keys_[i];
            keys_[i] = down;
            if (!edge) continue;
            used = used || i <= int(MenuKey::Back);
            target.press(i < kKeys - 1 ? static_cast<MenuKey>(i) : MenuKey::Customize);
        }
        const bool escape = keyboard.key_down(VK_ESCAPE);
        escaped_ = escape && !escape_;
        escape_ = escape;
        return used || escaped_;
    }

    // Escape beim letzten poll neu gedrückt (während der Aufnahme bricht Escape nur diese ab).
    bool escaped() const { return escaped_; }

private:
    static constexpr int kKeys = 11;
    // In der Reihenfolge von MenuKey. Last Z: PC_menubar shows it for "Default Settings" and "Change to stock", which
    // are the same MenuKey as C here.
    static constexpr int kCodes[kKeys] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK,
                                          'C',   'D',     'Q',     'T',      'Z'};
    static_assert(int(MenuKey::Up) == 0 && int(MenuKey::Accept) == 4 && int(MenuKey::Tutorial) == kKeys - 2,
                  "kCodes folgt MenuKey");

    template <class Keyboard, class Target>
    void capture(const Keyboard& keyboard, Target& target) {
        if (!capturing_) {
            // Was beim Beginn schon gedrückt ist (die Eingabetaste), zählt nicht.
            capturing_ = true;
            joy_ready_ = false;
            for (int k = 0; k < 256; ++k) held_[k] = keyboard.key_down(k);
        }
        for (int k = 1; k < 256 && target.capturing(); ++k) {
            const bool down = keyboard.key_down(k);
            if (down && !held_[k]) {
                if (k == VK_BACK)
                    target.press(MenuKey::Back);
                else
                    target.capture_key(k);
            }
            held_[k] = down;
        }
        if (!target.capturing() || !target.options().joypad_tab()) return;
        if (!joystick_) joystick_ = std::make_unique<Joystick>(keyboard.handle());
        JoystickState now;
        if (!joystick_->poll(now)) return;
        if (!joy_ready_) {
            joy_before_ = now;
            joy_ready_ = true;
            return;
        }
        if (const JoyInput input = detect_joy_input(joy_before_, now)) target.capture_joy(input);
    }

    bool keys_[kKeys] = {};
    bool escape_ = false, escaped_ = false;
    bool held_[256] = {};  // Stand beim Warten auf eine Taste
    bool capturing_ = false;
    std::unique_ptr<Joystick> joystick_;  // nur während der Aufnahme im Reiter Joypad
    JoystickState joy_before_;
    bool joy_ready_ = false;
};

// The menus outside a race. While a name is typed the characters count (Keyboard::take_chars as in Window) and of the
// keys only Left and Right, for the cursor. Otherwise Escape is Back, as in the original (menu action Back, table
// 0x7032d8). Returns the characters that were typed outside a name, for the cheat codes of the main menu.
// Flow: wie FrontEndFlow (typing, type_char und was MenuInput::poll braucht).
template <class Keyboard, class Flow>
std::string poll_front_end(MenuInput& input, Keyboard& keyboard, Flow& flow) {
    struct Target {
        Flow& flow;
        bool typing;
        bool capturing() const { return flow.capturing(); }
        decltype(auto) options() const { return flow.options(); }
        void press(MenuKey key) {
            if (!typing || key == MenuKey::Left || key == MenuKey::Right) flow.press(key);
        }
        void capture_key(int k) { flow.capture_key(k); }
        void capture_joy(const JoyInput& j) { flow.capture_joy(j); }
    };
    // Take the characters every frame: what was typed before the name entry opened (also the Enter that opens it,
    // 0x7363a8) must not end up in the name.
    const std::string chars = keyboard.take_chars();
    Target target{flow, flow.typing()};
    input.poll(keyboard, target);
    if (target.typing) {
        for (const char c : chars) flow.type_char(c);
        return {};
    }
    if (input.escaped()) flow.press(MenuKey::Back);
    return flow.typing() ? std::string() : chars;
}

}  // namespace nfsu::frontend
