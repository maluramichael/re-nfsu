// SDL-Gegenstück zu joystick_win32.cpp (macOS, Linux): Pads und Lenkräder über SDL_Joystick. Achsen und Knöpfe
// kommen roh, wie DIJOYSTATE unter Windows (die Zuordnung auf Spielaktionen liegt in config/bindings, nicht hier).
#include <SDL.h>

#include <algorithm>

#include "core/log.h"
#include "platform/joystick.h"

namespace nfsu {
namespace {

float axis(SDL_Joystick* j, int i) {
    if (i >= SDL_JoystickNumAxes(j)) return 0;
    return std::max(-1.0f, float(SDL_JoystickGetAxis(j, i)) / 32767.0f);
}

constexpr Uint32 kRumbleMs = 200;  // renewed every frame, so a hanging game stops shaking by itself

}  // namespace

struct Joystick::Feedback {};  // SDL keeps the state of the motors itself

void Joystick::FeedbackDeleter::operator()(Feedback* f) const {
    std::default_delete<Feedback>{}(f);
}

// Strong motor for impacts, light motor for the road, as on an XInput pad under Windows.
void Joystick::set_feedback(const FeedbackSignal& s) {
    if (!device_) return;
    const auto motor = [](int strength) { return Uint16(std::clamp(strength, 0, 10000) * 65535LL / 10000); };
    SDL_JoystickRumble(static_cast<SDL_Joystick*>(device_), motor(s.jolt), motor(s.shake), kRumbleMs);
}

Joystick::Joystick(HWND window, int index) : window_(window), index_(index) {
    if (SDL_InitSubSystem(SDL_INIT_JOYSTICK) != 0) {
        log_line("Eingabe: SDL-Joystick nicht verfügbar: %s", SDL_GetError());
        return;
    }
    input_ = this;  // Merker: Untersystem läuft
    open();
}

Joystick::~Joystick() {
    close_device();
    if (input_) SDL_QuitSubSystem(SDL_INIT_JOYSTICK);
}

void Joystick::close_device() {
    if (!device_) return;
    SDL_JoystickClose(static_cast<SDL_Joystick*>(device_));
    device_ = nullptr;
    type_ = 0;
}

void Joystick::open() {
    if (!input_ || SDL_NumJoysticks() <= index_) return;
    SDL_Joystick* j = SDL_JoystickOpen(index_);
    if (!j) return;
    device_ = j;
    // Typ wie DI8DEVTYPE: 0x14 Joystick, 0x15 Pad, 0x16 Lenkrad.
    type_ = 0x14;
    if (SDL_IsGameController(index_)) type_ = 0x15;
    if (SDL_JoystickGetType(j) == SDL_JOYSTICK_TYPE_WHEEL) type_ = 0x16;
    log_line("Eingabe: %s (Typ 0x%x)", SDL_JoystickName(j), type_);
}

bool Joystick::poll(JoystickState& out) {
    if (!input_) return false;
    SDL_JoystickUpdate();
    if (device_ && !SDL_JoystickGetAttached(static_cast<SDL_Joystick*>(device_))) {
        log_line("Eingabe: Gerät nicht mehr lesbar, wird neu gesucht");
        close_device();
    }
    if (!device_) {
        if (++polls_ % 64 == 0) open();
        if (!device_) return false;
    }
    SDL_Joystick* j = static_cast<SDL_Joystick*>(device_);
    out.x = axis(j, 0);
    out.y = axis(j, 1);
    out.z = axis(j, 2);
    out.rx = axis(j, 3);
    out.ry = axis(j, 4);
    out.rz = axis(j, 5);
    out.buttons = 0;
    const int buttons = std::min(32, SDL_JoystickNumButtons(j));
    for (int i = 0; i < buttons; ++i)
        if (SDL_JoystickGetButton(j, i)) out.buttons |= 1u << i;
    out.pov = -1;
    if (SDL_JoystickNumHats(j) > 0) {
        switch (SDL_JoystickGetHat(j, 0)) {
            case SDL_HAT_UP:
                out.pov = 0;
                break;
            case SDL_HAT_RIGHTUP:
                out.pov = 4500;
                break;
            case SDL_HAT_RIGHT:
                out.pov = 9000;
                break;
            case SDL_HAT_RIGHTDOWN:
                out.pov = 13500;
                break;
            case SDL_HAT_DOWN:
                out.pov = 18000;
                break;
            case SDL_HAT_LEFTDOWN:
                out.pov = 22500;
                break;
            case SDL_HAT_LEFT:
                out.pov = 27000;
                break;
            case SDL_HAT_LEFTUP:
                out.pov = 31500;
                break;
            default:
                break;
        }
    }
    return true;
}

}  // namespace nfsu
