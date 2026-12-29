#include "game/opponent_ways.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr float kOnTheLine = 2.0f;  // m: closer to the line a way starts on it (0x6b74e4)
constexpr float kPerNode = 1.0f;    // m a way moves sideways from node to node (0x700638, 0x6b7650)

// Way past a car (0x45bae0, 0x45c0d0, 0x45c760, 0x45cea0)
constexpr float kSameLane = 2.0f;        // m (0x6b74cc)
constexpr float kRoomAhead = 5.0f;       // m between the bumpers to change the side (0x6b74d4)
constexpr float kRoomBeside = 5.0f;      // m of road next to both cars (0x6b74c0)
constexpr float kBesideRoad = 5.0f;      // m: a car this far off the road is not in the way (0x6cc954)
constexpr float kClearRacer = 2.0f;      // m between the cars (0x6b7504)
constexpr float kClearHuman = 1.5f;      // m (0x6b7508)
constexpr float kClearStanding = 5.0f;   // m (0x6b750c)
constexpr float kStanding = 5.0f;        // m/s (0x6b74fc)
constexpr float kEdgeMargin = 1.0f;      // m (0x700638)
constexpr float kPlanSeconds = 2.0f;     // (0x7006ec)
constexpr float kSidewaysLimit = 30.0f;  // m/s² (0x6b7530)
constexpr int kPlanSteps = 20;           // own: samples of the two seconds
constexpr float kPlanStep = kPlanSeconds / float(kPlanSteps);
constexpr float kNearHuman = 0.5f;  // m: the player is out of the way this much earlier (0x6b7560)

float toward(float from, float to, float step) {
    return from + std::clamp(to - from, -step, step);
}

float way_start(const OpponentBody& own) {
    return std::fabs(own.lateral) < kOnTheLine ? 0.0f : own.lateral;
}

}  // namespace

float bumpers(const OpponentBody& own, const Neighbour& n) {
    return own.half_length + n.half_length;
}

float beside(const OpponentBody& own, const Neighbour& n) {
    return own.half_width + n.half_width;
}

std::vector<float> drift_to(const ActionInput& in, float goal, float margin) {
    std::vector<float> out;
    out.reserve(in.nodes.size());
    float offset = way_start(in.own);
    for (const PathNode& n : in.nodes) {
        offset = n.keep_on_road(toward(offset, goal, kPerNode), in.own.half_width + margin);
        out.push_back(offset);
    }
    return out;
}

namespace {

// How far beside the other car the way goes (0x45cea0). Own rule: a car that is further away already stays there. The
// original adds that distance to the widths, so its way moves out a little more in every frame, up to the edge.
float distance_beside(const OpponentBody& own, const Neighbour& n) {
    const float room = std::fabs(n.speed) <= kStanding ? kClearStanding : n.human ? kClearHuman : kClearRacer;
    return std::max(beside(own, n) + room, std::fabs(n.place.lateral - own.lateral));
}

// The way at this distance from the car, straight between two nodes.
float offset_at(const ActionInput& in, const std::vector<float>& offsets, float distance) {
    float from = 0, before = in.own.lateral;
    for (size_t i = 0; i < offsets.size(); ++i) {
        const float to = in.nodes[i].distance;
        if (distance < to) return before + (offsets[i] - before) * (distance - from) / (to - from);
        from = to;
        before = offsets[i];
    }
    return before;
}

}  // namespace

// 0x459b30, here only for what the way adds to the bends of the line: the driver brakes for those by the speeds of the
// road.
bool drivable(const ActionInput& in, const std::vector<float>& offsets) {
    const float square = in.own.speed * in.own.speed;
    float from = 0, before = in.own.lateral;
    for (size_t i = 0; i + 1 < offsets.size(); ++i) {
        const float in_length = in.nodes[i].distance - from;
        const float out_length = in.nodes[i + 1].distance - in.nodes[i].distance;
        if (in_length > 1.0f && out_length > 1.0f) {
            const float bend = (offsets[i + 1] - offsets[i]) / out_length - (offsets[i] - before) / in_length;
            if (std::fabs(bend) * 2.0f / (in_length + out_length) * square > kSidewaysLimit) return false;
        }
        from = in.nodes[i].distance;
        before = offsets[i];
    }
    return true;
}

namespace {

// 0x456780: is the car beside or ahead?
bool in_the_way(const OpponentBody& own, const Neighbour& n) {
    return !n.other_level && n.gap > -(bumpers(own, n) - (n.human ? kNearHuman : 0.0f));
}

// In float: Windows computes parts of a double expression with 24 bits, the other systems do not.
float travelled(float speed, float accel, int plan_steps) {
    const float t = kPlanStep * float(plan_steps);
    if (accel < 0 && speed + accel * t < 0) return -0.5f * speed * speed / accel;  // stands by then
    return speed * t + 0.5f * accel * t * t;
}

}  // namespace

// 0x457590, 0x4576b0: both cars as boxes on their ways. The original knows the way of the other car, here it keeps its
// distance from the line.
bool free_of_contact(const ActionInput& in, const std::vector<float>& offsets) {
    for (const Neighbour& n : in.others) {
        if (!in_the_way(in.own, n)) continue;
        for (int i = 0; i <= kPlanSteps; ++i) {
            const float own = travelled(in.own.speed, in.own.accel, i);
            const float other = n.gap + travelled(n.speed, n.accel, i);
            if (std::fabs(other - own) < bumpers(in.own, n) &&
                std::fabs(n.place.lateral - offset_at(in, offsets, own)) < beside(in.own, n))
                return false;
        }
    }
    return true;
}

// 0x45c760: straight to the lane beside the car two nodes before it, then along beside it. Own rule: every car is
// taken to drive on for the two seconds, the original does that only for the player.
std::vector<float> beside_way(const ActionInput& in, const Neighbour& n, bool left) {
    if (n.place.outside() >= kBesideRoad) return drift_to(in, 0.0f, 0.0f);
    const float shift = distance_beside(in.own, n);
    const float room = in.own.half_width + kEdgeMargin;
    const float goal =
        std::min(std::max(n.place.lateral + (left ? -shift : shift), n.place.left + room), n.place.right - room);
    size_t before = 0;
    while (before < in.nodes.size() && in.nodes[before].distance < n.gap) ++before;
    const float ramp = before > 2 ? in.nodes[before - 3].distance : 0.0f;
    const float hold = n.gap + std::max(0.0f, n.speed) * kPlanSeconds;
    std::vector<float> out;
    out.reserve(in.nodes.size());
    float offset = goal;
    for (const PathNode& node : in.nodes) {
        if (node.distance < ramp)
            offset = in.own.lateral + (goal - in.own.lateral) * node.distance / ramp;
        else
            offset = node.distance <= hold ? goal : toward(offset, 0.0f, kPerNode);
        offset = node.keep_on_road(offset, in.own.half_width);
        out.push_back(offset);
    }
    return out;
}

// 0x45c0d0, without the curve ahead that decides when both cars are on the line and more than 50 m apart.
Sides natural_sides(const OpponentBody& own, const Neighbour& n) {
    const bool room_ahead = n.gap > bumpers(own, n) + kRoomAhead;
    const float need = beside(own, n) + kRoomBeside;
    const bool left_fits = n.place.left <= n.place.lateral - need, right_fits = n.place.lateral + need <= n.place.right;
    Sides s;
    if (std::fabs(own.lateral - n.place.lateral) < kSameLane && room_ahead)
        s = {true, true};
    else if (own.lateral <= n.place.lateral)
        s = {true, false};
    else
        s = {false, true};
    if (s.left_natural && !left_fits && right_fits && room_ahead) return {false, true};
    if (s.right_natural && !right_fits && left_fits && room_ahead) return {true, false};
    return s;
}

bool side_fits(const OpponentBody& own, const Neighbour& n, bool left) {
    const float need = beside(own, n) + kRoomBeside, lateral = n.place.lateral - own.lateral;
    return left ? n.place.left <= lateral - need : lateral + need <= n.place.right;
}

}  // namespace nfsu
