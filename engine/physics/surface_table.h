#pragma once
// Fahrbahnbeläge: Griff und Rollwiderstand je Belag (GroundHit::surface, im Rad wheel+0x150).

namespace nfsu {

struct SurfaceGrip {
    float grip = 1;     // +0x04: Faktor auf die Haftgrenze (Wheel::ForceClampAndWorld, 0x5878a2)
    float slide = 1;    // +0x08: Faktor auf die Gleitreibung (0x587546)
    float rolling = 1;  // +0x0c: Faktor auf den Rollwiderstand des Rads (Wheel::GetDerivative, 0x5871af)
};

constexpr int kSurfaceCount = 29;

// Zeile der Belagtabelle 0x6ef2f0 (Speed.exe 1.4). Außerhalb von 0..28 wie Asphalt.
const SurfaceGrip& surface_grip(int surface);

}  // namespace nfsu
