#pragma once
// Menütasten aus dem Tastaturzustand (Window::key_down meldet nur gedrückt oder nicht): Flanken von Pfeilen, Enter,
// Rücktaste, C und Escape, dazu die Aufnahme für die Tastenbelegung. Menü (FrontEnd) und Pausemenü nutzen es.
#include <windows.h>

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

    // true: dieses Bild gehörte dem Menü (Menütaste gedrückt oder die Belegung wartet auf eine Eingabe).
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
            used = true;
            target.press(static_cast<MenuKey>(i));
        }
        const bool escape = keyboard.key_down(VK_ESCAPE);
        escaped_ = escape && !escape_;
        escape_ = escape;
        return used || escaped_;
    }

    // Escape beim letzten poll neu gedrückt (während der Aufnahme bricht Escape nur diese ab).
    bool escaped() const { return escaped_; }

private:
    static constexpr int kKeys = 7;
    // In der Reihenfolge von MenuKey.
    static constexpr int kCodes[kKeys] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, 'C'};
    static_assert(int(MenuKey::Up) == 0 && int(MenuKey::Accept) == 4 && int(MenuKey::Customize) == kKeys - 1,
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

}  // namespace nfsu::frontend
