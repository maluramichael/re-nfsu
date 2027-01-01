#pragma once
// The first drift driver of the autopilot (a rule of our own). Nobody else is on the track in a drift race, so the
// drive can be computed ahead: every 0.2 s a beam search strings together short pieces of input, each run with a copy
// of the car, the walls and the drift scoring (multiplier, decay, bonus surface). The first piece of the best chain is
// driven. The rest of the last chain stays in the race, so a good drift is not dropped half way.
#include <vector>

#include "autopilot/drift_driver.h"
#include "autopilot/parallel.h"
#include "game/route.h"
#include "physics/track_collision.h"

namespace nfsu::autopilot {

class DriftSearch : public DriftDriver {
public:
    // line and sim have to outlive the driver; line gives the points of the driving line (line_pose).
    DriftSearch(const AiDriver& line, const RaceSimulation& sim);

    VehicleControls drive(const Vehicle& car, float dt) override;
    void reset() override { hold_ = 0, chain_.clear(); }

private:
    struct Node {
        Vehicle car;
        DriftScoring points;
        DriftFrame frame;
        RouteCursor cursor;
        RouteSample here;        // place on the route
        float extra = 0;         // progress and penalties so far, in drift points
        float value = 0;         // what the chain is worth
        std::vector<int> chain;  // index into the pieces of input
    };
    Node start(const Vehicle& car) const;
    // Drives one piece of input and values the result.
    void extend(Node& node, int index) const;
    static float worth(const Node& node);
    // The best chains one piece longer.
    std::vector<Node> widen(const std::vector<Node>& beam) const;
    std::vector<int> best_chain(const Vehicle& car) const;
    VehicleControls piece(int index, const Vehicle& car, float distance) const;

    const Route& route_;
    const TrackCollision& collision_;
    const AiDriver& line_;
    const RaceSimulation& sim_;
    std::vector<int> chain_;  // the best one of the last decision, without the piece being driven
    int now_ = 0;             // the piece being driven
    int frame_ = 0;           // frames since the last decision
    float hold_ = 0;          // s until the next decision
    VehicleControls current_;
    mutable ProbeThreads probes_;  // the pieces of widen
};

}  // namespace nfsu::autopilot
