#pragma once
// What the two drift drivers of the autopilot have in common (autopilot/drift_search, autopilot/drift_planner). Both
// try inputs with copies of the car, the real physics and a copy of the race's drift scoring. The race itself is only
// read.
#include "game/ai_driver.h"
#include "game/drift_scoring.h"
#include "game/race_simulation.h"
#include "physics/vehicle.h"

namespace nfsu::autopilot {

class DriftDriver {
public:
    DriftDriver() = default;
    DriftDriver(const DriftDriver&) = delete;
    DriftDriver(DriftDriver&&) = delete;
    DriftDriver& operator=(const DriftDriver&) = delete;
    DriftDriver& operator=(DriftDriver&&) = delete;
    virtual ~DriftDriver() = default;

    // Inputs for the next frame. car is the car that carries them out.
    virtual VehicleControls drive(const Vehicle& car, float dt) = 0;
    // After a reset of the car: plan anew.
    virtual void reset() = 0;
};

// Back to the driving line. distance: place of the car on the route. Above max_speed (m/s) he lifts off.
VehicleControls follow_drift_line(const AiDriver& line, const Vehicle& car, float distance, float max_speed);

// The frame for the scoring where a probe run starts.
DriftFrame probe_frame(const RaceSimulation& sim, const Vehicle& car);
// The same after one physics step of the probe run. impact: hardest hit on a wall, laps: driven in this step.
void advance_probe_frame(DriftFrame& frame, const Vehicle& car, float impact, float laps);

}  // namespace nfsu::autopilot
