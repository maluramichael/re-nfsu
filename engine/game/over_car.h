#pragma once
// The developer switch -overcar.

namespace nfsu {

// Faktoren des Über-Autos, 1 = wie das Spiel.
struct OverCar {
    float power = 1.0f;
    float grip = 1.0f;
    bool active() const { return power != 1.0f || grip != 1.0f; }
};

}  // namespace nfsu
