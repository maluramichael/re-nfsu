#pragma once
// Spielereingabe: Quellen (Tastatur, später DirectInput 8 für Lenkräder und Pads) liefern Aktionen,
// PlayerInput macht daraus VehicleControls und Tastendruck-Ereignisse.
// Vorbild: DirectInput-8-Aktionstabelle "NFS Underground Game" (Caliko06 docs/re/hud_input.md,
// Tabelle 0x702c98, 40 Zeilen zu 0x28 Byte, dwSemantic +4 = 0x81000400 | DIK).
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

#include "physics/vehicle.h"
#include "platform/joystick.h"

namespace nfsu {

class Window;

// Aktionen in der Reihenfolge der uAppData-Werte der Tabelle 0x702c98 (1..0xe).
enum class GameAction : int {
    Throttle,   // 1
    Brake,      // 2
    Left,       // 3
    Right,      // 4
    Handbrake,  // 5
    Nitrous,    // 6
    ShiftUp,    // 7
    ShiftDown,  // 8
    LookBack,   // 9
    Camera,     // 0xa
    Hud,        // 0xb
    Pause,      // 0xc
    Respot,     // 0xe
    Count
};

constexpr size_t kGameActionCount = static_cast<size_t>(GameAction::Count);

// Zustand aller Aktionen in einem Frame. Digitale Quellen setzen 0 oder 1, analoge Zwischenwerte.
struct ActionState {
    std::array<float, kGameActionCount> value{};
    float steer_axis = 0;     // -1..1, positiv = links; nur gültig mit has_steer_axis (Lenkrad, Stick)
    bool has_steer_axis = false;

    float get(GameAction a) const { return value[static_cast<size_t>(a)]; }
    // Mehrere Quellen: der größte Wert gewinnt.
    void raise(GameAction a, float v) {
        float& slot = value[static_cast<size_t>(a)];
        if (v > slot) slot = v;
    }
};

// Eine Eingabequelle. DirectInput 8 (EnumDevicesBySemantics wie Input::Init 0x405660) kommt als weitere Quelle dazu.
class InputSource {
public:
    virtual ~InputSource() = default;
    virtual void poll(ActionState& state) = 0;
};

struct KeyBinding {
    GameAction action;
    int virtual_key;
};

// Standardbelegung der Tastatur aus 0x702c98, DIK-Codes in Win32-Tastencodes übersetzt.
// Beide Umschalttasten (DIK 0x36, 0x2a) werden VK_SHIFT, weil Window links und rechts nicht trennt.
const std::vector<KeyBinding>& default_keyboard_bindings();

// Tastatur über Window::key_down (WM_KEYDOWN/WM_KEYUP).
class KeyboardSource final : public InputSource {
public:
    explicit KeyboardSource(const Window& window, std::vector<KeyBinding> bindings = default_keyboard_bindings());
    void poll(ActionState& state) override;

private:
    const Window& window_;
    std::vector<KeyBinding> bindings_;
};

// Belegung eines DirectInput-Geräts. Eigene Vorgabe, weil die Achsenbelegung der Geräteplätze (+0x244..+0x268) nicht
// gelesen ist: X lenkt (RealDriver::JoyHandler_Steer 0x461840, Mitte 0, rechts negativ), Y nach vorn Gas, nach hinten
// Bremse, Totzone 0.1; Knöpfe 0 Nitro, 1 Handbremse, 2 runter, 3 hoch, 4 Rückblick, 5 Kamera, 6 Zurücksetzen.
void map_joystick(const JoystickState& j, ActionState& state);

class JoystickSource final : public InputSource {
public:
    explicit JoystickSource(HWND window) : joystick_(window) {}
    void poll(ActionState& state) override;
    const Joystick& joystick() const { return joystick_; }

private:
    Joystick joystick_;
};

class PlayerInput {
public:
    // Quellen gehören PlayerInput.
    void add_source(std::unique_ptr<InputSource> source);

    // Einmal je Frame: alle Quellen abfragen, Flanken bilden.
    void update();

    bool held(GameAction a) const { return current_.get(a) > 0.5f; }
    bool pressed(GameAction a) const { return held(a) && !(previous_.get(a) > 0.5f); }

    void set_automatic(bool automatic) { automatic_ = automatic; }
    bool automatic() const { return automatic_; }

    // Fahrbefehle für diesen Frame (Schaltwunsch nur im Frame des Tastendrucks).
    VehicleControls controls() const;

    const ActionState& state() const { return current_; }

private:
    std::vector<std::unique_ptr<InputSource>> sources_;
    ActionState current_, previous_;
    bool automatic_ = true;
};

}  // namespace nfsu
