// Eingabe: Zuordnung eines DirectInput-Geräts auf die Spielaktionen (game/player_input, platform/joystick).
#include <cmath>
#include <string>

#include "check.h"
#include "game/player_input.h"
#include "platform/joystick.h"

using namespace nfsu;
using nfsu::test::check;

NFSU_TEST(input_joystick_mapping) {
    JoystickState j;
    ActionState s;
    map_joystick(j, s);
    check(!s.has_steer_axis && s.get(GameAction::Throttle) == 0 && s.get(GameAction::Brake) == 0,
          "Mitte: keine Lenkachse (Tasten lenken weiter), kein Gas");
    j.x = 1.0f;   // ganz rechts
    j.y = -1.0f;  // ganz vorn
    j.buttons = 1u | (1u << 3);
    map_joystick(j, s = ActionState{});
    check(s.has_steer_axis && std::fabs(s.steer_axis + 1.0f) < 1e-6f, "rechts lenkt rechts (steer -1)");
    check(s.get(GameAction::Throttle) == 1.0f && s.get(GameAction::Brake) == 0, "vorn ist Vollgas");
    check(s.get(GameAction::Nitrous) == 1.0f && s.get(GameAction::ShiftUp) == 1.0f, "Knopf 0 Nitro, Knopf 3 hoch");
    j = JoystickState{};
    j.y = 0.55f;
    j.pov = 27000;
    map_joystick(j, s = ActionState{});
    check(std::fabs(s.get(GameAction::Brake) - 0.5f) < 1e-4f && s.get(GameAction::Left) == 1.0f,
          "halb zurück bremst halb (Totzone 0.1), Steuerkreuz links");

    Joystick none(nullptr);
    JoystickState out;
    const bool read = none.poll(out);
    check(read == none.connected(),
          std::string("ohne Fenster: Gerät ") + (none.connected() ? "da" : "keins") + ", kein Absturz");
}
