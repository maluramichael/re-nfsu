#pragma once
// Fahrbahnbeläge: Griff, Rollwiderstand und Rauschen je Belag (GroundHit::surface, im Rad wheel+0x150).

namespace nfsu {

struct SurfaceGrip {
    float grip = 1;     // +0x04: Faktor auf die Haftgrenze (Wheel::ForceClampAndWorld, 0x5878a2)
    float slide = 1;    // +0x08: Faktor auf die Gleitreibung (0x587546)
    float rolling = 1;  // +0x0c: Faktor auf den Rollwiderstand des Rads (Wheel::GetDerivative, 0x5871af)
};

constexpr int kSurfaceCount = 29;

// Zeile der Belagtabelle 0x6ef2f0 (Speed.exe 1.4). Außerhalb von 0..28 wie Asphalt.
const SurfaceGrip& surface_grip(int surface);

// Noise2D_Value 0x441d80: value noise over (x, y) for rough ground, in metres. Frequency +0x18 and amplitude +0x1c of
// the surface row, 16 lattice values 0x7009d8, lattice hash (-5*i*j - 3*(i+1)*(j+1)) & 15, bilinear. Roads (0..7)
// have amplitude 0. Read by the suspension (0x5870e8) and the camera.
float surface_noise(int surface, float x, float y);

}  // namespace nfsu
