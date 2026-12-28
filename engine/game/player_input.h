#pragma once
// Spielereingabe: Quellen (Tastatur, später DirectInput 8 für Lenkräder und Pads) liefern Aktionen,
// PlayerInput macht daraus VehicleControls und Tastendruck-Ereignisse.
// Vorbild: DirectInput-8-Aktionstabelle "NFS Underground Game" (Caliko06 docs/re/hud_input.md,
// Tabelle 0x702c98, 40 Zeilen zu 0x28 Byte, dwSemantic +4 = 0x81000400 | DIK).
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

#include "config/bindings.h"  // GameAction und die Belegungstabelle
#include "physics/vehicle.h"
#include "platform/joystick.h"

namespace nfsu {

class Window;

// Zustand aller Aktionen in einem Frame. Digitale Quellen setzen 0 oder 1, analoge Zwischenwerte.
struct ActionState {
    std::array<float, kGameActionCount> value{};
    float steer_axis = 0;  // -1..1, positiv = links; nur gültig mit has_steer_axis (Lenkrad, Stick)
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
    // What the car does to the driver's hands (platform/feedback.h); only a device with motors plays it.
    virtual void feedback(const FeedbackSignal&) {}
};

struct KeyBinding {
    GameAction action;
    int virtual_key;
};

// Die belegten Tasten der Tabelle als Liste. Beide Umschalttasten (DIK 0x36, 0x2a) werden VK_SHIFT, weil Window
// links und rechts nicht trennt.
std::vector<KeyBinding> keyboard_bindings(const ControlBindings& bindings);
// Split screen on one keyboard (own keys, the PC original has no second player): W S A D drive, G handbrake, F nitro,
// E Q shift, V camera, X look back, T respot. The first player keeps his bindings without these keys.
std::vector<KeyBinding> second_player_bindings();
std::vector<KeyBinding> without_keys(std::vector<KeyBinding> bindings, const std::vector<KeyBinding>& taken);
// Standardbelegung der Tastatur aus 0x702c98 (config/bindings.h, default_bindings).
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

// Auslenkung eines Joystick-Eingangs 0..1 (Achsen mit Totzone 0.1, Knöpfe und Steuerkreuz 0 oder 1).
float joy_value(const JoystickState& j, const JoyInput& input);
// Neu betätigter Eingang seit "before" (zum Belegen): ein Knopf, das Steuerkreuz oder eine um mehr als die Hälfte
// bewegte Achse. Nichts: Kind::None.
JoyInput detect_joy_input(const JoystickState& before, const JoystickState& now);

// Belegung eines DirectInput-Geräts. Die Vorgabe (default_bindings) ist eigene, weil die Achsenbelegung der
// Geräteplätze (+0x244..+0x268) nicht gelesen ist: X lenkt (RealDriver::JoyHandler_Steer 0x461840, Mitte 0, rechts
// negativ), Y nach vorn Gas, nach hinten Bremse; Knöpfe 0 Nitro, 1 Handbremse, 2 runter, 3 hoch, 4 Rückblick,
// 5 Kamera, 6 Zurücksetzen. Das Steuerkreuz lenkt immer zusätzlich, solange es nicht anders belegt ist.
void map_joystick(const JoystickState& j, ActionState& state, const ControlBindings& bindings = default_bindings());

// Eingaben aus einem Zustand, den jemand anders füllt (Autopilot): wie ein weiteres Gamepad. pad muss die Quelle
// überleben.
class PadSource final : public InputSource {
public:
    explicit PadSource(const ActionState& pad) : pad_(pad) {}
    void poll(ActionState& state) override {
        for (size_t i = 0; i < kGameActionCount; ++i) state.raise(static_cast<GameAction>(i), pad_.value[i]);
        if (pad_.has_steer_axis) state.steer_axis = pad_.steer_axis, state.has_steer_axis = true;
    }

private:
    const ActionState& pad_;
};

class JoystickSource final : public InputSource {
public:
    explicit JoystickSource(HWND window, const ControlBindings& bindings = default_bindings(), int index = 0)
        : joystick_(window, index), bindings_(bindings) {}
    void poll(ActionState& state) override;
    void feedback(const FeedbackSignal& signal) override { joystick_.set_feedback(signal); }
    const Joystick& joystick() const { return joystick_; }

private:
    Joystick joystick_;
    ControlBindings bindings_;
};

class PlayerInput {
public:
    // Quellen gehören PlayerInput.
    void add_source(std::unique_ptr<InputSource> source);
    // Neue Belegung im laufenden Rennen: Quellen weg, danach neu hinzufügen. Der letzte Stand bleibt, damit eine
    // noch gehaltene Taste nicht als neu gedrückt gilt.
    void clear_sources() { sources_.clear(); }
    void feedback(const FeedbackSignal& signal) {
        for (const auto& source : sources_) source->feedback(signal);
    }

    // Einmal je Frame: alle Quellen abfragen, Flanken bilden.
    void update();

    bool held(GameAction a) const { return current_.get(a) > 0.5f; }
    bool pressed(GameAction a) const { return held(a) && !(previous_.get(a) > 0.5f); }

    void set_automatic(bool automatic) { automatic_ = automatic; }
    bool automatic() const { return automatic_; }

    // Drag: without it the driver works the clutch (VehicleControls::shift_assist).
    void set_shift_assist(bool on) { shift_assist_ = on; }

    // Fahrbefehle für diesen Frame (Schaltwunsch nur im Frame des Tastendrucks).
    VehicleControls controls() const;

    const ActionState& state() const { return current_; }

private:
    std::vector<std::unique_ptr<InputSource>> sources_;
    ActionState current_, previous_;
    bool automatic_ = true;
    bool shift_assist_ = true;
};

}  // namespace nfsu
