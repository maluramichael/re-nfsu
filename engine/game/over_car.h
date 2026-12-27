#pragma once
// The developer switch -overcar and what the autopilot drives with.
#include "physics/car_info.h"

namespace nfsu {

// Faktoren des Über-Autos, 1 = wie das Spiel.
struct OverCar {
    float power = 1.0f;
    float grip = 1.0f;
    bool active() const { return power != 1.0f || grip != 1.0f; }
};
// Das Über-Auto, mit dem der Autopilot die Karriere fährt (Vorgabe von -autopilot und -showcase).
constexpr OverCar kAutopilotCar{3.0f, 2.2f};
// In drift events it gets less extra grip: the factor also multiplies the downforce (Vehicle::aero_forces), with 2.2
// the car no longer slides and loses to the scoring opponents (NFS-4010, docs/durchspielen.md).
constexpr OverCar kAutopilotDriftCar{3.0f, 1.6f};
constexpr OverCar autopilot_car(DriveMode mode) {
    return mode == DriveMode::Drift ? kAutopilotDriftCar : kAutopilotCar;
}

}  // namespace nfsu
