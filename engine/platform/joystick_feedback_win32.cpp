// Plays a FeedbackSignal: DirectInput 8 effects on a device with force feedback (as EZWheel of Speed.exe 1.4,
// 0x41bda0 / 0x419900 / 0x41c070), else the two motors of an XInput pad (an addition, the original leaves those still).
// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): dinput.h reads it
#define DIRECTINPUT_VERSION 0x0800
#include <dinput.h>

#include <algorithm>
#include <memory>

#include "core/log.h"
#include "platform/joystick.h"

namespace nfsu {
namespace {

constexpr DWORD kJoltLength = 150000, kJoltPeriod = 75000;  // microseconds, 0x41a8c0

struct Vibration {  // XINPUT_VIBRATION; the headers of the XP toolset have no XInput
    WORD low = 0, high = 0;
};
using SetVibration = DWORD(WINAPI*)(DWORD, Vibration*);

// The XInput of the system, loaded when a pad first shakes (XP has 9.1.0 or 1.3).
SetVibration load_xinput() {
    for (const char* name : {"xinput1_4.dll", "xinput1_3.dll", "xinput9_1_0.dll"})
        if (HMODULE dll = LoadLibraryA(name))
            // NOLINTNEXTLINE(bugprone-casting-through-void): through void* for GetProcAddress, otherwise C4191
            return reinterpret_cast<SetVibration>(reinterpret_cast<void*>(GetProcAddress(dll, "XInputSetState")));
    return nullptr;
}

WORD motor(int strength) {
    return WORD(std::clamp(strength, 0, 10000) * 65535LL / 10000);
}

// One effect on the steering axis. It exists from its first use on. A playing effect changes without starting again,
// otherwise a wave that changes every frame would never swing; a pulse that has run out by itself needs stop() first.
class Effect {
public:
    Effect() = default;
    Effect(const Effect&) = delete;
    Effect& operator=(const Effect&) = delete;
    Effect(Effect&&) = delete;
    Effect& operator=(Effect&&) = delete;
    ~Effect() { drop(); }

    template <class T>
    void play(IDirectInputDevice8A* device, const GUID& type, T specific, DWORD duration = INFINITE) {
        if (effect_ && type != type_) drop();
        DWORD axis = DIJOFS_X;
        LONG direction = 1;  // as the original
        DIEFFECT e{};
        e.dwSize = sizeof(e);
        e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
        e.dwDuration = duration;
        e.dwGain = DI_FFNOMINALMAX;
        e.dwTriggerButton = DIEB_NOTRIGGER;
        e.cAxes = 1;
        e.rgdwAxes = &axis;
        e.rglDirection = &direction;
        e.cbTypeSpecificParams = sizeof(T);
        e.lpvTypeSpecificParams = &specific;
        if (effect_) {
            effect_->SetParameters(&e, DIEP_TYPESPECIFICPARAMS | (playing_ ? 0 : DIEP_START));
            playing_ = true;
            return;
        }
        if (FAILED(device->CreateEffect(type, &e, &effect_, nullptr))) {
            effect_ = nullptr;
            return;
        }
        type_ = type;
        effect_->Start(1, 0);
        playing_ = true;
    }

    void stop() {
        if (effect_) effect_->Stop();
        playing_ = false;
    }

private:
    void drop() {
        if (effect_) effect_->Release();
        effect_ = nullptr;
        playing_ = false;
    }

    IDirectInputEffect* effect_ = nullptr;
    bool playing_ = false;
    GUID type_{};
};

DICONDITION condition(int coefficient, int saturation) {
    DICONDITION c{};
    c.lPositiveCoefficient = c.lNegativeCoefficient = coefficient;
    c.dwPositiveSaturation = c.dwNegativeSaturation = DWORD(saturation);
    return c;
}

DIPERIODIC periodic(int magnitude, DWORD period_us) {
    DIPERIODIC p{};
    p.dwMagnitude = DWORD(magnitude);
    p.dwPeriod = period_us;
    return p;
}

const GUID& wave_guid(FeedbackWave wave) {
    if (wave == FeedbackWave::Square) return GUID_Square;
    return wave == FeedbackWave::Triangle ? GUID_Triangle : GUID_Sine;
}

}  // namespace

struct Joystick::Feedback {
    bool forces = false;  // DirectInput force feedback, else XInput motors
    FeedbackSignal last;
    Effect spring, damper, steer, shake, jolt;
    SetVibration vibrate = nullptr;
    Vibration motors;
    DWORD user = 0;

    Feedback() = default;
    Feedback(const Feedback&) = delete;
    Feedback& operator=(const Feedback&) = delete;
    Feedback(Feedback&&) = delete;
    Feedback& operator=(Feedback&&) = delete;
    ~Feedback() {
        Vibration off;
        if (vibrate && (motors.low || motors.high)) vibrate(user, &off);
    }

    void play_forces(IDirectInputDevice8A* d, const FeedbackSignal& s) {
        if (s.spring != last.spring) {
            if (s.spring)
                spring.play(d, GUID_Spring, condition(s.spring, s.spring));
            else
                spring.stop();
        }
        if (s.damper != last.damper) {
            if (s.damper)
                damper.play(d, GUID_Damper, condition(s.damper, 10000));
            else
                damper.stop();
        }
        if (s.steer != last.steer) {
            if (s.steer)
                steer.play(d, GUID_ConstantForce, DICONSTANTFORCE{s.steer});
            else
                steer.stop();
        }
        if (s.shake != last.shake || s.shake_period_ms != last.shake_period_ms || s.shake_wave != last.shake_wave) {
            if (s.shake)
                shake.play(d, wave_guid(s.shake_wave), periodic(s.shake, DWORD(s.shake_period_ms) * 1000));
            else
                shake.stop();
        }
        if (s.jolt_start) {
            jolt.stop();
            jolt.play(d, GUID_Square, periodic(s.jolt, kJoltPeriod), kJoltLength);
        }
    }

    // Strong motor for impacts, light motor for the road.
    void play_motors(const FeedbackSignal& s) {
        const Vibration next{motor(s.jolt), motor(s.shake)};
        if (next.low == motors.low && next.high == motors.high) return;
        if (!vibrate) vibrate = load_xinput();
        if (!vibrate) return;
        motors = next;
        vibrate(user, &motors);
    }
};

void Joystick::FeedbackDeleter::operator()(Feedback* f) const {
    std::default_delete<Feedback>{}(f);
}

// Effects need the device for this program alone, so it takes it only when the first one plays: the key capture of the
// options opens the same device a second time.
void Joystick::start_feedback() {
    feedback_.reset(std::make_unique<Feedback>().release());
    feedback_->user = DWORD(index_);  // assumption: the n-th game controller is XInput user n
    auto* d = static_cast<IDirectInputDevice8A*>(device_);
    DIDEVCAPS caps{};
    caps.dwSize = sizeof(caps);
    if (FAILED(d->GetCapabilities(&caps)) || !(caps.dwFlags & DIDC_FORCEFEEDBACK)) return;
    d->Unacquire();
    feedback_->forces = SUCCEEDED(d->SetCooperativeLevel(window_, DISCL_EXCLUSIVE | DISCL_BACKGROUND));
    if (!feedback_->forces) d->SetCooperativeLevel(window_, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND);
    d->Acquire();
    log_line("Input: force feedback %s", feedback_->forces ? "on" : "not available, the device is taken");
}

void Joystick::set_feedback(const FeedbackSignal& s) {
    if (!device_) return;
    const bool silent = !s.spring && !s.damper && !s.steer && !s.shake && !s.jolt;
    if (!feedback_ && silent) return;
    if (!feedback_) start_feedback();
    if (feedback_->forces)
        feedback_->play_forces(static_cast<IDirectInputDevice8A*>(device_), s);
    else
        feedback_->play_motors(s);
    feedback_->last = s;
}

}  // namespace nfsu
