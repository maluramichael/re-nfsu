#pragma once
// What goes into a car (VehicleControls), what it can do (PerformanceMeasure) and what a wheel shows after a step
// (WheelState), for physics/vehicle.h.
#include <optional>

#include "core/math.h"

namespace nfsu {

// Eingaben eines Fahrers als Pedale und Lenkung (RealDriver +0x294 Gas, +0x29c Bremse, +0x2ac Handbremse,
// +0x28c Lenkung). Die Pedallogik 0x461a60 macht daraus Gas, Bremse und Rückwärtswunsch.
struct VehicleControls {
    float throttle = 0;  // 0..1
    float brake = 0;     // 0..1; im Stand wird sie zum Rückwärtsgas (0x461a60)
    float steer = 0;     // -1..1, positiv = links
    // rad, positive = left: the wheels take this angle at once, steer and its limits do not count (AI, 0x4603d0).
    std::optional<float> wheel_angle;
    float handbrake = 0;  // 0..1
    int shift = 0;        // +1 hoch, -1 runter: einmalige Anforderung je Tastendruck (nur ohne Automatik)
    bool automatic = true;
    // A driver that shifts by itself holds the reverse gear: throttle and brake stay what they are (AI, 0x45f909).
    bool reverse_gear = false;
    float clutch = 0;  // clutch pedal 0..1, 1 = pressed; only without the shift assist
    bool shift_assist =
        true;              // off (drag, manual gears): the driver works the clutch, RealDriver+0x284 = 3 instead of 1
    bool nitrous = false;  // Nitrotaste gedrückt (einmal je Druck): 0x431900 -> CarState::StartNitrous 0x4654f0
};

// What a car does with full throttle on a flat road, worked out from its data (0x57f2b0).
struct PerformanceMeasure {
    int car_class = 3;     // RideInfo+0x424, 0 fastest to 3
    float value = 0;       // RideInfo+0x428, integral of acceleration less drag over the speed
    float to_100_mph = 0;  // the same integral up to 100 mph only, for the bar of the menus (0x5802c0)
    float top_speed = 0;   // m/s, where the drag takes all of the acceleration
};

// Darstellungs- und Effektwerte eines Rads, nach jedem step() aktuell.
struct WheelState {
    Vec3 contact;        // Aufstandspunkt in der Welt (wheel+0x130)
    Vec3 hub;            // Radmitte in der Welt (wheel+0xa0)
    bool front = false;  // Klassifikation über das Vorzeichen der Radposition
    bool left = false;
    float drive_share = 0;           // Anteil am Antriebsmoment ohne Sperrwirkung (0.5 * Achsanteil)
    bool grounded = false;           // Bodenkontakt (wheel+0x155)
    float load = 0;                  // Radlast in kN (wheel+0x158)
    float compression = 0;           // Einfederung in m (Suspension+0x1c), > 0 eingefedert
    float steer = 0;                 // Lenkwinkel des Rads in rad (TwoWheelAckermanSteering 0x588240)
    float slip_angle = 0;            // Schräglaufwinkel in rad
    float slip_speed = 0;            // r*omega - v_längs in m/s (wheel+0x160)
    float spin_rate = 0;             // rad/s (wheel+0x28)
    float spin_angle = 0;            // Drehwinkel für die Darstellung, rad (wheel+0x24)
    float grip_scale = 1;            // wheel+0x178
    int surface = 0;                 // Belag unter dem Rad (wheel+0x150)
    float grip_use = 0;              // |F| / Haftgrenze, 0..1 (wheel+0x168)
    float skid = 0;                  // Schlupf für Qualm und Spuren, 0..1: |slip| / 6 (wie CarState+0x384 in 0x4789d0)
    bool sliding = false;            // Gleitzweig von 0x587330 (wheel+0x154)
    bool locked = false;             // blockiert durch Bremse (wheel+0x10c)
    float force_x = 0, force_y = 0;  // Reifenkraft im Radsystem, kN (wheel+0x118/+0x11c)
};

}  // namespace nfsu
