#define DIRECTINPUT_VERSION 0x0800
#include "platform/joystick.h"

// initguid.h: die GUIDs aus dinput.h (IID, Achsen für c_dfDIJoystick) hier definieren; dxguid.lib fehlt im XP-SDK.
#include <initguid.h>
#include <dinput.h>

#include "core/log.h"

namespace nfsu {
namespace {

constexpr long kRange = 1000;  // DIPROP_RANGE -1000..1000

IDirectInput8A* di(void* p) {
    return static_cast<IDirectInput8A*>(p);
}
IDirectInputDevice8A* dev(void* p) {
    return static_cast<IDirectInputDevice8A*>(p);
}

struct Wanted {
    int skip = 0;  // devices to pass over before the wanted one
    DIDEVICEINSTANCEA found{};
};

BOOL CALLBACK nth_device(const DIDEVICEINSTANCEA* instance, void* context) {
    Wanted& w = *static_cast<Wanted*>(context);
    if (w.skip-- > 0) return DIENUM_CONTINUE;
    w.found = *instance;
    return DIENUM_STOP;
}

// Achsen auf -1000..1000 legen, damit jedes Gerät dieselbe Skala liefert (Geräte ohne Achse lehnen ab).
BOOL CALLBACK set_range(const DIDEVICEOBJECTINSTANCEA* object, void* context) {
    DIPROPRANGE range{};
    range.diph.dwSize = sizeof(range);
    range.diph.dwHeaderSize = sizeof(range.diph);
    range.diph.dwHow = DIPH_BYID;
    range.diph.dwObj = object->dwType;
    range.lMin = -kRange;
    range.lMax = kRange;
    static_cast<IDirectInputDevice8A*>(context)->SetProperty(DIPROP_RANGE, &range.diph);
    return DIENUM_CONTINUE;
}

float axis(LONG v) {
    return float(v) / float(kRange);
}

}  // namespace

Joystick::Joystick(HWND window, int index) : window_(window), index_(index) {
    IDirectInput8A* input = nullptr;
    if (FAILED(DirectInput8Create(GetModuleHandleA(nullptr), DIRECTINPUT_VERSION, IID_IDirectInput8A,
                                  reinterpret_cast<void**>(&input), nullptr))) {
        log_line("Eingabe: DirectInput 8 nicht verfügbar");
        return;
    }
    input_ = input;
    open();
}

Joystick::~Joystick() {
    close_device();
    if (input_) di(input_)->Release();
}

void Joystick::close_device() {
    if (!device_) return;
    feedback_.reset();
    dev(device_)->Unacquire();
    dev(device_)->Release();
    device_ = nullptr;
    type_ = 0;
}

void Joystick::open() {
    if (!input_) return;
    Wanted wanted;
    wanted.skip = index_;
    di(input_)->EnumDevices(DI8DEVCLASS_GAMECTRL, nth_device, &wanted, DIEDFL_ATTACHEDONLY);
    const DIDEVICEINSTANCEA& found = wanted.found;
    if (found.guidInstance == GUID{}) return;
    IDirectInputDevice8A* d = nullptr;
    if (FAILED(di(input_)->CreateDevice(found.guidInstance, &d, nullptr))) return;
    if (FAILED(d->SetDataFormat(&c_dfDIJoystick)) ||
        FAILED(d->SetCooperativeLevel(window_, DISCL_NONEXCLUSIVE | DISCL_BACKGROUND))) {
        d->Release();
        return;
    }
    d->EnumObjects(set_range, d, DIDFT_AXIS);
    // Selbstzentrierung aus wie OpenChannel 0x418ee0.
    DIPROPDWORD center{};
    center.diph.dwSize = sizeof(center);
    center.diph.dwHeaderSize = sizeof(center.diph);
    center.diph.dwHow = DIPH_DEVICE;
    center.dwData = DIPROPAUTOCENTER_OFF;
    d->SetProperty(DIPROP_AUTOCENTER, &center.diph);
    device_ = d;
    type_ = int(GET_DIDEVICE_TYPE(found.dwDevType));
    log_line("Eingabe: %s (Typ 0x%x)", found.tszProductName, type_);
}

bool Joystick::poll(JoystickState& out) {
    if (!device_) {
        if (input_ && ++polls_ % 64 == 0) open();
        if (!device_) return false;
    }
    IDirectInputDevice8A* d = dev(device_);
    if (FAILED(d->Poll())) {
        d->Acquire();
        d->Poll();
    }
    DIJOYSTATE s{};
    if (FAILED(d->GetDeviceState(sizeof(s), &s))) {
        if (FAILED(d->Acquire()) || FAILED(d->GetDeviceState(sizeof(s), &s))) {
            log_line("Eingabe: Gerät nicht mehr lesbar, wird neu gesucht");
            close_device();
            return false;
        }
    }
    out.x = axis(s.lX);
    out.y = axis(s.lY);
    out.z = axis(s.lZ);
    out.rx = axis(s.lRx);
    out.ry = axis(s.lRy);
    out.rz = axis(s.lRz);
    out.buttons = 0;
    for (int i = 0; i < 32; ++i)
        if (s.rgbButtons[i] & 0x80) out.buttons |= 1u << i;
    out.pov = LOWORD(s.rgdwPOV[0]) == 0xffff ? -1 : int(s.rgdwPOV[0]);
    return true;
}

}  // namespace nfsu
