#include "game/player_input.h"

#include <cmath>

#include <utility>

#include "platform/window.h"

namespace nfsu {

const std::vector<KeyBinding>& default_keyboard_bindings() {
    // Tabelle 0x702c98 (gelesen im Abbild, Zeile: uAppData, DIK). Je Aktion zwei Tasten.
    static const std::vector<KeyBinding> bindings = {
        {GameAction::Throttle, VK_UP},       // DIK 0xc8
        {GameAction::Throttle, VK_NUMPAD8},  // DIK 0x48
        {GameAction::Brake, VK_DOWN},        // DIK 0xd0
        {GameAction::Brake, VK_NUMPAD5},     // DIK 0x4c
        {GameAction::Left, VK_LEFT},         // DIK 0xcb
        {GameAction::Left, VK_NUMPAD4},      // DIK 0x4b
        {GameAction::Right, VK_RIGHT},       // DIK 0xcd
        {GameAction::Right, VK_NUMPAD6},     // DIK 0x4d
        {GameAction::ShiftUp, VK_INSERT},    // DIK 0xd2
        {GameAction::ShiftUp, 'A'},          // DIK 0x1e
        {GameAction::ShiftDown, VK_DELETE},  // DIK 0xd3
        {GameAction::ShiftDown, 'Z'},        // DIK 0x2c
        {GameAction::Handbrake, VK_SHIFT},   // DIK 0x36 rechts, 0x2a links
        {GameAction::Nitrous, VK_SPACE},     // DIK 0x39
        {GameAction::Nitrous, 'N'},          // DIK 0x31
        {GameAction::Hud, 'Q'},              // DIK 0x10
        {GameAction::Hud, '5'},              // DIK 0x06
        {GameAction::Camera, 'C'},           // DIK 0x2e
        {GameAction::Camera, VK_RETURN},     // DIK 0x1c
        {GameAction::LookBack, 'B'},         // DIK 0x30
        {GameAction::LookBack, VK_CONTROL},  // DIK 0x9d (rechte Strg)
        {GameAction::Pause, VK_ESCAPE},      // DIK 0x01 (Window schließt bei Esc derzeit das Fenster)
        {GameAction::Pause, 'P'},            // DIK 0x19
        {GameAction::Respot, 'R'},           // DIK 0x13
        {GameAction::Respot, VK_HOME},       // DIK 0xc7
    };
    return bindings;
}

KeyboardSource::KeyboardSource(const Window& window, std::vector<KeyBinding> bindings)
    : window_(window), bindings_(std::move(bindings)) {}

void KeyboardSource::poll(ActionState& state) {
    for (const KeyBinding& b : bindings_)
        if (window_.key_down(b.virtual_key)) state.raise(b.action, 1.0f);
}

void PlayerInput::add_source(std::unique_ptr<InputSource> source) {
    if (source) sources_.push_back(std::move(source));
}

void PlayerInput::update() {
    previous_ = current_;
    current_ = ActionState{};
    for (const auto& s : sources_) s->poll(current_);
}

void map_joystick(const JoystickState& j, ActionState& state) {
    constexpr float kDead = 0.1f;
    auto live = [&](float v) { return v > kDead ? (v - kDead) / (1.0f - kDead) : 0.0f; };
    if (std::fabs(j.x) > kDead) {
        state.steer_axis = -(j.x > 0 ? live(j.x) : -live(-j.x));
        state.has_steer_axis = true;
    }
    state.raise(GameAction::Throttle, live(-j.y));
    state.raise(GameAction::Brake, live(j.y));
    constexpr GameAction kButtons[7] = {GameAction::Nitrous, GameAction::Handbrake, GameAction::ShiftDown,
                                        GameAction::ShiftUp, GameAction::LookBack,  GameAction::Camera,
                                        GameAction::Respot};
    for (int i = 0; i < 7; ++i)
        if (j.buttons & (1u << i)) state.raise(kButtons[i], 1.0f);
    // Steuerkreuz links/rechts wie die Pfeiltasten (90 Grad = rechts, 270 Grad = links).
    if (j.pov >= 0) {
        const int deg = j.pov / 100;
        if (deg > 45 && deg < 135) state.raise(GameAction::Right, 1.0f);
        if (deg > 225 && deg < 315) state.raise(GameAction::Left, 1.0f);
    }
}

void JoystickSource::poll(ActionState& state) {
    JoystickState j;
    if (joystick_.poll(j)) map_joystick(j, state);
}

VehicleControls PlayerInput::controls() const {
    VehicleControls c;
    c.throttle = current_.get(GameAction::Throttle);
    c.brake = current_.get(GameAction::Brake);
    c.handbrake = current_.get(GameAction::Handbrake);
    // Lenkachse (RealDriver::JoyHandler_Steer 0x461840: (b-128) * -1/128) hat Vorrang vor den Tasten.
    c.steer = current_.has_steer_axis ? current_.steer_axis
                                      : current_.get(GameAction::Left) - current_.get(GameAction::Right);
    c.automatic = automatic_;
    if (pressed(GameAction::ShiftUp))
        c.shift = 1;
    else if (pressed(GameAction::ShiftDown))
        c.shift = -1;
    c.nitrous = pressed(GameAction::Nitrous);
    return c;
}

}  // namespace nfsu
