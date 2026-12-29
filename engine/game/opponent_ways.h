#pragma once
// Ways of an opponent past another car, as offsets from its racing line for the nodes ahead, and whether it can drive
// them (Speed.exe 1.4, 0x45c0d0 to 0x45cea0). The actions (game/opponent_actions.h) choose between them.
#include <cstddef>
#include <optional>
#include <vector>

#include "game/opponent_path.h"

namespace nfsu {

// Where the opponent points, as cosines: 1 is straight at it, 0 across.
struct Facing {
    float target = 1;  // the point it steers at, from the direction it moves in (0x4556d0)
    float line = 1;    // the racing line at the next node (0x451cb0)
    float road = 1;    // along the road
    float across = 0;  // to the right across the road
};

// The opponent itself. Lateral values are m to the right of its racing line.
struct OpponentBody {
    float speed = 0;  // m/s along the road
    float accel = 0;  // m/s² along the road
    float lateral = 0;
    float half_width = 1.0f;
    float half_length = 2.3f;
    float side_speed = 0;   // m/s to the right across the road
    float braking = 10.0f;  // m/s² with all the grip of the tyres
    int wheels_on_ground = 4;
    float upright = 1.0f;     // z of the axis through the roof: 1 on level ground, 0 on the side
    float forward_speed = 0;  // m/s along its heading, negative backwards
    float along = 0;          // m/s along the road, negative the wrong way
    float outside = -1.0f;    // m beyond the edge of the road
    float front_touch = 0;    // s that something has been touching its front (TouchTimer)
    float rear_touch = 0;
    Facing facing;
};

// Another car (record of the neighbour list, 0x57a910).
struct Neighbour {
    size_t id = 0;
    float gap = 0;  // m along the road between the centres, ahead is positive
    float speed = 0;
    float accel = 0;
    RoadBeside place;
    float half_width = 1.0f;
    float half_length = 2.3f;
    bool human = false;
    bool traffic = false;
    bool backing = false;      // an opponent that backs out: it counts as larger (0x4579a6)
    float side_speed = 0;      // m/s to the right across the road, only of traffic and of a backing car
    bool other_level = false;  // on a bridge above or a road below
    bool touches = false;      // a racer that hit the opponent in the last step
    // Only of traffic out of a side street: m ahead to the far edge of that street.
    std::optional<float> side_street_end;
};

struct ActionInput {
    double race_seconds = 0;
    float dt = 0;
    OpponentBody own;
    const std::vector<Neighbour>& others;
    const std::vector<PathNode>& nodes;
};

// Where a driver wants to be: on its line or on one side of a car. It outlasts the action that chose it (driver
// +0x398).
enum class LaneSide { Line, Left, Right };
struct Lane {
    LaneSide side = LaneSide::Line;
    size_t car = 0;     // the one it goes past
    bool wide = false;  // 4 m further out, round an oncoming car
    float offset = 0;   // m to the right of the line, only with LaneSide::Line
};
[[nodiscard]] bool same_lane(const Lane& a, const Lane& b);

// Which sides of a car are the natural ones to pass it (0x45c0d0).
struct Sides {
    bool left_natural = false;
    bool right_natural = false;
};
[[nodiscard]] Sides natural_sides(const OpponentBody& own, const Neighbour& n);
// 0x45b9f0: at low speed a side needs room for both cars.
[[nodiscard]] bool side_fits(const OpponentBody& own, const Neighbour& n, LaneSide side);

// 0x45c370: from node to node 1 m closer to the goal, margin: m kept free to the edge.
[[nodiscard]] std::vector<float> drift_to(const ActionInput& in, float goal, float margin);
// The same towards the closer edge of the road, as far as it goes (0x45c370, modes 3 and 4).
[[nodiscard]] std::vector<float> drift_to_edge(const ActionInput& in);

inline constexpr float kPlanSeconds = 2.0f;  // (0x7006ec)
inline constexpr int kPlanSteps = 20;        // own: samples of the two seconds
inline constexpr float kPlanStep = kPlanSeconds / float(kPlanSteps);
struct Contact {
    size_t car = 0;
    int step = 0;  // of the plan, kPlanStep each
};
// The first car that is hit within 2 s on this way. claimed: this one is left out.
[[nodiscard]] std::optional<Contact> first_contact(const ActionInput& in, const std::vector<float>& offsets,
                                                   std::optional<size_t> claimed);

// A lane as a way from where the car is now.
struct PlannedWay {
    Lane lane;
    std::vector<float> offsets;
    bool natural = false;   // the open side, with all the room it wants
    bool drivable = false;  // false: too sharp a swerve, or the car stands beside the road
    std::optional<Contact> contact;

    [[nodiscard]] bool clear() const { return drivable && !contact; }
    // The driver trusts the open side of a car and does not look at that car any more (driver +0x3e8).
    [[nodiscard]] std::optional<size_t> claimed() const;
};
// Natural: on the side its car leaves open.
enum class LaneKind { Plain, Natural };
[[nodiscard]] LaneKind kind_of(const ActionInput& in, const Lane& lane);
[[nodiscard]] PlannedWay try_lane(const ActionInput& in, const Lane& lane, LaneKind kind);

// 0x45b150: the lane of now, the line, then both sides of every car ahead. Without a clear one it says which car it
// would hit.
[[nodiscard]] PlannedWay plan_round(const ActionInput& in, const Lane& now);

[[nodiscard]] const Neighbour* find_neighbour(const ActionInput& in, size_t id);
// 0x456780: is the car beside or ahead?
[[nodiscard]] bool in_the_way(const OpponentBody& own, const Neighbour& n);

// Half of both cars together.
[[nodiscard]] float bumpers(const OpponentBody& own, const Neighbour& n);
[[nodiscard]] float beside(const OpponentBody& own, const Neighbour& n);

}  // namespace nfsu
