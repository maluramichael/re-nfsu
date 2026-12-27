#include "game/player_input.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "platform/window.h"

namespace nfsu {

std::vector<KeyBinding> keyboard_bindings(const ControlBindings& bindings) {
    std::vector<KeyBinding> out;
    for (size_t i = 0; i < kGameActionCount; ++i)
        for (const int vk : bindings.action[i].keys)
            if (vk != 0) out.push_back({static_cast<GameAction>(i), vk});
    return out;
}

std::vector<KeyBinding> second_player_bindings() {
    using A = GameAction;
    return {{A::Throttle, 'W'},  {A::Brake, 'S'},    {A::Left, 'A'},    {A::Right, 'D'},
            {A::Handbrake, 'G'}, {A::Nitrous, 'F'},  {A::ShiftUp, 'E'}, {A::ShiftDown, 'Q'},
            {A::Camera, 'V'},    {A::LookBack, 'X'}, {A::Respot, 'T'}};
}

std::vector<KeyBinding> without_keys(std::vector<KeyBinding> bindings, const std::vector<KeyBinding>& taken) {
    const auto used = [&](const KeyBinding& b) {
        return std::any_of(taken.begin(), taken.end(),
                           [&](const KeyBinding& t) { return t.virtual_key == b.virtual_key; });
    };
    bindings.erase(std::remove_if(bindings.begin(), bindings.end(), used), bindings.end());
    return bindings;
}

const std::vector<KeyBinding>& default_keyboard_bindings() {
    static const std::vector<KeyBinding> bindings = keyboard_bindings(default_bindings());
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

float joy_value(const JoystickState& j, const JoyInput& input) {
    constexpr float kDead = 0.1f;
    auto live = [&](float v) { return v > kDead ? (v - kDead) / (1.0f - kDead) : 0.0f; };
    const float axes[6] = {j.x, j.y, j.z, j.rx, j.ry, j.rz};
    switch (input.kind) {
        case JoyInput::Kind::Button:
            return (j.buttons & (1u << (input.index & 31))) ? 1.0f : 0.0f;
        case JoyInput::Kind::AxisPlus:
            return live(axes[input.index % 6]);
        case JoyInput::Kind::AxisMinus:
            return live(-axes[input.index % 6]);
        case JoyInput::Kind::Pov: {
            if (j.pov < 0) return 0.0f;
            const int away = std::abs((j.pov / 100 - input.index * 90 + 540) % 360 - 180);
            return away < 45 ? 1.0f : 0.0f;
        }
        default:
            return 0.0f;
    }
}

JoyInput detect_joy_input(const JoystickState& before, const JoystickState& now) {
    for (int i = 0; i < 32; ++i)
        if ((now.buttons & ~before.buttons) & (1u << i)) return {JoyInput::Kind::Button, i};
    if (before.pov < 0 && now.pov >= 0) return {JoyInput::Kind::Pov, ((now.pov + 4500) / 9000) % 4};
    const float from[6] = {before.x, before.y, before.z, before.rx, before.ry, before.rz};
    const float to[6] = {now.x, now.y, now.z, now.rx, now.ry, now.rz};
    for (int i = 0; i < 6; ++i)
        if (std::fabs(to[i]) > 0.6f && std::fabs(to[i] - from[i]) > 0.5f)
            return {to[i] > 0 ? JoyInput::Kind::AxisPlus : JoyInput::Kind::AxisMinus, i};
    return {};
}

void map_joystick(const JoystickState& j, ActionState& state, const ControlBindings& bindings) {
    float left = 0, right = 0;
    bool pov_used[4] = {};
    for (size_t i = 0; i < kGameActionCount; ++i) {
        const GameAction a = static_cast<GameAction>(i);
        const JoyInput& input = bindings.action[i].joy;
        if (input.kind == JoyInput::Kind::Pov) pov_used[input.index % 4] = true;
        const float v = joy_value(j, input);
        const bool axis = input.kind == JoyInput::Kind::AxisPlus || input.kind == JoyInput::Kind::AxisMinus;
        // Lenken auf einer Achse bleibt analog (positiv = links), sonst gilt der Eingang wie eine Taste.
        if (axis && a == GameAction::Left)
            left = v;
        else if (axis && a == GameAction::Right)
            right = v;
        else if (v > 0)
            state.raise(a, v);
    }
    if (left > 0 || right > 0) {
        state.steer_axis = left - right;
        state.has_steer_axis = true;
    }
    // Steuerkreuz links/rechts wie die Pfeiltasten (90 Grad = rechts, 270 Grad = links).
    if (!pov_used[3] && joy_value(j, {JoyInput::Kind::Pov, 3}) > 0) state.raise(GameAction::Left, 1.0f);
    if (!pov_used[1] && joy_value(j, {JoyInput::Kind::Pov, 1}) > 0) state.raise(GameAction::Right, 1.0f);
}

void JoystickSource::poll(ActionState& state) {
    JoystickState j;
    if (joystick_.poll(j)) map_joystick(j, state, bindings_);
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
    c.shift_assist = shift_assist_;
    c.clutch = current_.get(GameAction::Clutch);
    if (pressed(GameAction::ShiftUp))
        c.shift = 1;
    else if (pressed(GameAction::ShiftDown))
        c.shift = -1;
    c.nitrous = pressed(GameAction::Nitrous);
    return c;
}

}  // namespace nfsu
