#pragma once
// Belegungstabelle: Spielaktionen und welche Taste bzw. welcher Joystick-Eingang sie auslöst. Reine Daten ohne
// Fenster und Grafik; game/player_input wertet sie aus, die Optionen (frontend/options_screens) und der Launcher
// ändern sie, config/settings speichert sie in nfsu.ini (Schlüssel bind_<aktion>, Spieler 2 bind2_<aktion>).
// Vorbild: DirectInput-8-Aktionstabelle "NFS Underground Game" (Caliko06 docs/re/hud_input.md, Tabelle 0x702c98):
// je Aktion zwei Tasten. Die Tastennamen sind eigene englische Namen (Annahme: das Spiel nimmt die von Windows).
#include <array>
#include <cstddef>
#include <string>

namespace nfsu {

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
    Clutch,     // not in the table: the original has the pedal (event 0x97, 0x98 in 0x461ff0), but no key for it
    Count
};

constexpr size_t kGameActionCount = static_cast<size_t>(GameAction::Count);

// Ein Eingang eines DirectInput-Geräts (platform/joystick.h, JoystickState).
struct JoyInput {
    enum class Kind { None, Button, AxisPlus, AxisMinus, Pov };
    Kind kind = Kind::None;
    int index = 0;  // Button 0..31; Achse 0..5 (X, Y, Z, RX, RY, RZ); Pov 0..3 (oben, rechts, unten, links)

    bool operator==(const JoyInput& o) const { return kind == o.kind && index == o.index; }
    bool operator!=(const JoyInput& o) const { return !(*this == o); }
    explicit operator bool() const { return kind != Kind::None; }
};

struct ActionBinding {
    std::array<int, 2> keys{};  // Win32-Tastencodes, 0 = frei (erste und zweite Taste)
    JoyInput joy;

    bool operator==(const ActionBinding& o) const { return keys == o.keys && joy == o.joy; }
};

struct ControlBindings {
    std::array<ActionBinding, kGameActionCount> action{};

    ActionBinding& operator[](GameAction a) { return action[static_cast<size_t>(a)]; }
    const ActionBinding& operator[](GameAction a) const { return action[static_cast<size_t>(a)]; }
    bool operator==(const ControlBindings& o) const { return action == o.action; }

    // Taste auf Platz slot (0, 1) der Aktion legen. Dieselbe Taste bei anderen Aktionen wird frei, damit eine Taste
    // nie zwei Dinge tut.
    void bind_key(GameAction a, int slot, int virtual_key);
    void bind_joy(GameAction a, const JoyInput& input);
};

// Tastatur aus 0x702c98 (DIK-Codes als Win32-Tastencodes), Joystick: eigene Vorgabe (game/player_input.h).
const ControlBindings& default_bindings();
// Player 2 in split screen (own choice, the PC original has no second player): W S A D drive, G handbrake, F nitrous,
// E Q shift, V camera, X look back, T respot. The controller is laid out like the one of player 1.
const ControlBindings& default_second_bindings();

// Tasten, die man belegen kann. Nicht dabei: Maustasten, Alt, die Windows-Tasten und die Rücktaste (sie verlässt
// das Rennen und geht im Menü zurück).
bool is_bindable_key(int virtual_key);

std::string key_name(int virtual_key);  // "Up", "Num 8", "A"; "None" bei 0
int parse_key_name(const std::string& name);
std::string joy_name(const JoyInput& input);  // "Joy 1", "Joy X-", "POV Left"; "None"
JoyInput parse_joy_name(const std::string& name);

// Eine Zeile der ini: "Up, Num 8, Joy Y-". Fehlende Plätze heißen "None".
std::string format_binding(const ActionBinding& b);
// false bei unbekanntem Namen, b bleibt dann unverändert. Leerer Text: alles frei.
bool parse_binding(const std::string& text, ActionBinding& b);

}  // namespace nfsu
