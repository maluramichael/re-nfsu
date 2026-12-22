#pragma once
// Schmale Schnittstelle zwischen Rennablauf/KI und dem Fahrzeug. Das Paket "race" kennt kein Fahrzeugmodell:
// Der Integrator liest diese Werte aus dem Fahrzeug und gibt DriveControls an es weiter.
#include <cmath>

#include "core/math.h"
#include "core/sim_math.h"

namespace nfsu {

// Zustand eines Autos in Weltkoordinaten (Meter, z oben, Caliko06 track.md "Collision").
struct VehicleState {
    Vec3 position;
    Vec3 forward = {1, 0, 0};  // Blickrichtung der Karosserie (muss nicht normiert sein)
    Vec3 velocity;             // m/s

    float speed() const { return std::sqrt(dot(velocity, velocity)); }
    // Geschwindigkeit entlang forward, negativ beim Rückwärtsfahren.
    float forward_speed() const { return dot(velocity, normalize(forward)); }
    // Kurswinkel in der x/y-Ebene: atan2(y, x).
    float heading() const { return sim::atan2(forward.y, forward.x); }
};

// Bedienung eines Autos durch Spieler oder KI.
// steer: -1..1. Positiv vergrößert den Kurswinkel atan2(y, x) (Drehung gegen den Uhrzeigersinn, von +z aus
// gesehen). Absichtlich nicht "links/rechts", weil die Händigkeit der Darstellung in dieser Engine noch offen ist.
struct DriveControls {
    float steer = 0;
    float throttle = 0;    // 0..1
    float brake = 0;       // 0..1
    bool reverse = false;  // throttle treibt rückwärts
};

}  // namespace nfsu
