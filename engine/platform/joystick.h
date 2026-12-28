#pragma once
// DirectInput 8 für Lenkräder, Pads und Joysticks wie EZWheel 0x418e10 / 0x419220 (Caliko06 docs/re/hud_input.md,
// Abschnitt Eingabe): DirectInput8Create, EnumDevices Klasse Spielgeräte, SetDataFormat DIJOYSTATE, nicht exklusiv
// im Hintergrund, je Bild Poll, Acquire, GetDeviceState. Das Spiel zählt alle 32 Abfragen neu auf (0x419ea0); hier
// alle 64 Abfragen, solange kein Gerät da ist.
#include <cstdint>
#include <memory>

#include "platform/feedback.h"
#include "platform/os.h"

namespace nfsu {

// Achsen -1..1 (Mitte 0), Knöpfe als Bitmaske (Bit i = Knopf i gedrückt), Steuerkreuz in Hundertstelgrad
// oder -1.
struct JoystickState {
    float x = 0, y = 0, z = 0, rx = 0, ry = 0, rz = 0;
    uint32_t buttons = 0;
    int pov = -1;
};

class Joystick {
public:
    // index: the n-th connected game controller, 0 = first (split screen: player 2 takes the second).
    explicit Joystick(HWND window, int index = 0);
    ~Joystick();
    Joystick(const Joystick&) = delete;
    Joystick& operator=(const Joystick&) = delete;

    // false ohne Gerät oder wenn das Lesen scheitert (Gerät abgezogen); dann bleibt out unverändert.
    bool poll(JoystickState& out);
    bool connected() const { return device_ != nullptr; }
    // DI8DEVTYPE des Geräts (0x14 Joystick, 0x15 Pad, 0x16 Lenkrad, wie Slot +0x134), 0 ohne Gerät.
    int device_type() const { return type_; }
    // Plays the signal until the next call. A device that can neither push nor shake ignores it. SDL: the rumble of a
    // pad only, no forces on a wheel.
    void set_feedback(const FeedbackSignal& signal);

private:
    struct Feedback;  // the effects on the open device
    struct FeedbackDeleter {
        void operator()(Feedback* f) const;
    };

    void open();
    void close_device();
    void start_feedback();

    [[maybe_unused]] HWND window_;  // DirectInput braucht das Fenster, SDL nicht
    void* input_ = nullptr;         // IDirectInput8A*
    void* device_ = nullptr;        // IDirectInputDevice8A*
    int index_ = 0;
    int type_ = 0;
    int polls_ = 0;
    std::unique_ptr<Feedback, FeedbackDeleter> feedback_;
};

}  // namespace nfsu
