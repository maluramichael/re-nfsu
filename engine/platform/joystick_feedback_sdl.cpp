// Plays a FeedbackSignal through SDL (macOS, Linux): the forces of a wheel with SDL_Haptic, the same effects as
// joystick_feedback_win32.cpp plays with DirectInput, else the two motors of a pad.
#include <SDL.h>

#include <algorithm>
#include <array>
#include <memory>

#include "core/log.h"
#include "platform/feedback_effects.h"
#include "platform/joystick.h"

namespace nfsu {
namespace {

constexpr Uint32 kRumbleMs = 200;  // renewed every frame, so a hanging game stops shaking by itself

EffectSupport support_of(SDL_Haptic* h) {
    const unsigned has = SDL_HapticQuery(h);
    return {(has & SDL_HAPTIC_SPRING) != 0, (has & SDL_HAPTIC_DAMPER) != 0,   (has & SDL_HAPTIC_CONSTANT) != 0,
            (has & SDL_HAPTIC_SINE) != 0,   (has & SDL_HAPTIC_TRIANGLE) != 0, (has & SDL_HAPTIC_AUTOCENTER) != 0};
}

// A wheel without a spring effect centres itself instead (Logitech on Linux, hid-lg4ff). That is a setting of the
// device which stays after the program, and SDL does not switch it off when a device is opened from its joystick.
void stop_self_centring(SDL_Haptic* h) {
    const EffectSupport has = support_of(h);
    if (has.constant && has.autocenter && !has.spring) SDL_HapticSetAutocenter(h, 0);
}

struct CloseHaptic {
    void operator()(SDL_Haptic* h) const {
        stop_self_centring(h);
        SDL_HapticClose(h);  // takes its effects with it
        SDL_QuitSubSystem(SDL_INIT_HAPTIC);
    }
};
using Haptic = std::unique_ptr<SDL_Haptic, CloseHaptic>;

// The haptic side of a device that can push its steering axis, else null: a pad has motors only and keeps rumbling.
Haptic open_wheel(SDL_Joystick* j) {
    if (SDL_InitSubSystem(SDL_INIT_HAPTIC) != 0) return nullptr;
    SDL_Haptic* raw = SDL_HapticOpenFromJoystick(j);
    if (!raw) {
        SDL_QuitSubSystem(SDL_INIT_HAPTIC);
        return nullptr;
    }
    Haptic h(raw);
    if (!(SDL_HapticQuery(raw) & SDL_HAPTIC_CONSTANT)) return nullptr;
    stop_self_centring(raw);
    return h;
}

// DirectInput units 0..10000 on the scale of an SDL field.
int scaled(int strength, int full) {
    return std::clamp(strength, -10000, 10000) * full / 10000;
}

SDL_HapticEffect sdl_effect(const EffectChange& c) {
    SDL_HapticEffect e;
    SDL_zero(e);
    const Uint32 length = c.length_ms ? Uint32(c.length_ms) : SDL_HAPTIC_INFINITY;
    SDL_HapticDirection from{};
    from.type = SDL_HAPTIC_CARTESIAN;
    from.dir[0] = 1;  // as the DirectInput effects and the original
    switch (c.kind) {
        case EffectKind::Spring:
        case EffectKind::Damper:
            e.condition.type = Uint16(c.kind == EffectKind::Spring ? SDL_HAPTIC_SPRING : SDL_HAPTIC_DAMPER);
            e.condition.direction = from;
            e.condition.length = length;
            e.condition.right_coeff[0] = e.condition.left_coeff[0] = Sint16(scaled(c.level, 32767));
            e.condition.right_sat[0] = e.condition.left_sat[0] = Uint16(scaled(c.saturation, 65535));
            break;
        case EffectKind::Constant:
            e.constant.type = SDL_HAPTIC_CONSTANT;
            e.constant.direction = from;
            e.constant.length = length;
            e.constant.level = Sint16(scaled(c.level, 32767));
            break;
        default:  // fit_effect has turned the square wave into one of these two
            e.periodic.type = Uint16(c.kind == EffectKind::Triangle ? SDL_HAPTIC_TRIANGLE : SDL_HAPTIC_SINE);
            e.periodic.direction = from;
            e.periodic.length = length;
            e.periodic.period = Uint16(c.period_ms);
            e.periodic.magnitude = Sint16(scaled(c.level, 32767));
    }
    return e;
}

// One effect on the device. It exists from its first use on. A playing effect changes without starting again,
// otherwise a wave that changes every frame would never swing.
struct Effect {
    int id = -1;
    Uint16 type = 0;
    bool playing = false;

    void play(SDL_Haptic* h, SDL_HapticEffect e) {
        if (id >= 0 && type != e.type) {  // SDL cannot change the type of an effect
            SDL_HapticDestroyEffect(h, id);
            *this = {};
        }
        if (id < 0) {
            id = SDL_HapticNewEffect(h, &e);
            type = e.type;
            if (id < 0) return;
        } else if (SDL_HapticUpdateEffect(h, id, &e) != 0) {
            return;
        }
        if (!playing) playing = SDL_HapticRunEffect(h, id, 1) == 0;
    }

    void stop(SDL_Haptic* h) {
        if (id >= 0) SDL_HapticStopEffect(h, id);
        playing = false;
    }
};

}  // namespace

struct Joystick::Feedback {
    Haptic wheel;  // null: the motors of a pad
    EffectSupport support;
    std::array<Effect, kFeedbackSlots> effects;
    FeedbackSignal last;

    void play_forces(const FeedbackSignal& s) {
        for (const EffectChange& change : effect_changes(last, s)) {
            const auto c = fit_effect(change, support);
            if (!c) continue;
            if (c->kind == EffectKind::Autocenter) {
                SDL_HapticSetAutocenter(wheel.get(), c->level / 100);  // percent; macOS only knows on and off
                continue;
            }
            Effect& effect = effects[size_t(c->slot)];
            if (c->length_ms || !c->level) effect.stop(wheel.get());  // a pulse that has run out starts anew
            if (c->level) effect.play(wheel.get(), sdl_effect(*c));
        }
    }
};

void Joystick::FeedbackDeleter::operator()(Feedback* f) const {
    std::default_delete<Feedback>{}(f);
}

// Only when the first effect plays, as under Windows.
void Joystick::start_feedback() {
    feedback_.reset(std::make_unique<Feedback>().release());
    feedback_->wheel = open_wheel(static_cast<SDL_Joystick*>(device_));
    if (!feedback_->wheel) return;
    feedback_->support = support_of(feedback_->wheel.get());
    log_line("Input: force feedback on");
}

// Without forces: strong motor for impacts, light motor for the road, as on an XInput pad under Windows.
void Joystick::set_feedback(const FeedbackSignal& s) {
    if (!device_) return;
    if (!feedback_ && is_silent(s)) return;
    if (!feedback_) start_feedback();
    if (feedback_->wheel) {
        feedback_->play_forces(s);
    } else {
        const auto motor = [](int strength) { return Uint16(std::clamp(strength, 0, 10000) * 65535LL / 10000); };
        SDL_JoystickRumble(static_cast<SDL_Joystick*>(device_), motor(s.jolt), motor(s.shake), kRumbleMs);
    }
    feedback_->last = s;
}

}  // namespace nfsu
