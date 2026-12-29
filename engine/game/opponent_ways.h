#pragma once
// Ways of an opponent past another car, as offsets from its racing line for the nodes ahead, and whether it can drive
// them (Speed.exe 1.4, 0x45c0d0 to 0x45cea0). The actions (game/opponent_actions.h) choose between them.
#include <cstddef>
#include <vector>

#include "game/opponent_path.h"

namespace nfsu {

// The opponent itself. Lateral values are m to the right of its racing line.
struct OpponentBody {
    float speed = 0;  // m/s along the road
    float accel = 0;  // m/s² along the road
    float lateral = 0;
    float half_width = 1.0f;
    float half_length = 2.3f;
};

// Another racer (record of the neighbour list, 0x57a910).
struct Neighbour {
    size_t id = 0;
    float gap = 0;  // m along the road between the centres, ahead is positive
    float speed = 0;
    float accel = 0;
    RoadBeside place;
    float half_width = 1.0f;
    float half_length = 2.3f;
    bool human = false;
    bool other_level = false;  // on a bridge above or a road below
};

struct ActionInput {
    double race_seconds = 0;
    float dt = 0;
    OpponentBody own;
    const std::vector<Neighbour>& others;
    const std::vector<PathNode>& nodes;
    bool avoiding = false;  // the action Avoid is at work, rank 300
};

// Which sides of a car are the natural ones to pass it (0x45c0d0).
struct Sides {
    bool left_natural = false;
    bool right_natural = false;
};
[[nodiscard]] Sides natural_sides(const OpponentBody& own, const Neighbour& n);
// 0x45b9f0: at low speed a side needs room for both cars.
[[nodiscard]] bool side_fits(const OpponentBody& own, const Neighbour& n, bool left);

// 0x45c370: from node to node 1 m closer to the goal, margin: m kept free to the edge.
[[nodiscard]] std::vector<float> drift_to(const ActionInput& in, float goal, float margin);
[[nodiscard]] std::vector<float> beside_way(const ActionInput& in, const Neighbour& n, bool left);

[[nodiscard]] bool drivable(const ActionInput& in, const std::vector<float>& offsets);
[[nodiscard]] bool free_of_contact(const ActionInput& in, const std::vector<float>& offsets);

// Half of both cars together.
[[nodiscard]] float bumpers(const OpponentBody& own, const Neighbour& n);
[[nodiscard]] float beside(const OpponentBody& own, const Neighbour& n);

}  // namespace nfsu
