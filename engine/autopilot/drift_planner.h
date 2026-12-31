#pragma once
// The drift driver of the autopilot for further attempts (a rule of our own): every 0.2 s he tries a few inputs with
// copies of the car and the real physics, each held for a moment and then back to the line, and takes the best one.
// What counts is what the drift scoring counts (speed squared times slip, only forward on the route), less hits on
// walls, distance from the driving line and leaving the road.
#include "autopilot/drift_driver.h"
#include "game/route.h"
#include "physics/track_collision.h"

namespace nfsu::autopilot {

class DriftPlanner : public DriftDriver {
public:
    // line and sim have to outlive the driver; line gives the points of the driving line (line_pose).
    // max_speed (m/s): above it he lifts off while following the line.
    // score: instead of the own estimate every probe run counts with a copy of the scoring of the race, so it knows
    // multiplier, decay and bonus surface.
    DriftPlanner(const AiDriver& line, const RaceSimulation& sim, float max_speed, bool score);

    VehicleControls drive(const Vehicle& car, float dt) override;
    void reset() override { hold_ = 0; }

private:
    struct Plan {
        float steer;
        float throttle;
        float brake;
        float handbrake;
    };
    float evaluate(Vehicle car, const Plan& first) const;

    const Route& route_;
    const TrackCollision& collision_;
    const AiDriver& line_;
    const RaceSimulation& sim_;
    float max_speed_;
    bool score_;
    VehicleControls current_;
    float hold_ = 0;
};

}  // namespace nfsu::autopilot
