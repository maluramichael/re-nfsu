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
constexpr float kLeastSegment = 0.4f;   // s between two points of the check for bends (0x6b7528)
constexpr float kFirstSwerve = 0.5f;    // s for the turn into the way (0x6b752c)
constexpr float kNaturalBonus = 1.2f;   // 0x6b74bc
constexpr float kSameScore = 0.1f;      // 0x6cc7b8
constexpr int kSameStep = 1;            // contacts this close count as at the same time (0.1 s, 0x6cc7b8)
constexpr float kWider = 4.0f;          // m further out round an oncoming car (0x6b74f8)
constexpr float kReachSeconds = 3.0f;   // cars so far ahead count (0x462390, 0x7006f0)
constexpr float kReachMinimum = 50.0f;  // m (0x700680)
constexpr float kTrafficGrown = 1.3f;   // traffic counts as so much larger (0x6b7554)
constexpr float kNearHuman = 0.5f;      // m: the player is out of the way this much earlier (0x6b7560)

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

std::vector<float> drift_to_edge(const ActionInput& in) {
    if (in.nodes.empty()) return {};
    const PathNode& here = in.nodes.front();
    const bool left = std::fabs(here.left - in.own.lateral) < std::fabs(here.right - in.own.lateral);
    std::vector<float> out;
    out.reserve(in.nodes.size());
    float offset = way_start(in.own);
    for (const PathNode& n : in.nodes) {
        offset = n.keep_on_road(offset + (left ? -kPerNode : kPerNode), in.own.half_width);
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

// Where the other car is beside the racing line at this node. Racers keep their distance from the line, traffic keeps
// its lane while the line changes over.
float lateral_at(const Neighbour& n, const PathNode& node) {
    return n.traffic ? n.place.lateral + n.place.line - node.line : n.place.lateral;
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

namespace {

// 0x459b30, here only for what the way adds to the bends of the line: the driver brakes for those by the speeds of the
// road. Points closer than 0.4 s are taken together.
bool drivable(const ActionInput& in, const std::vector<float>& offsets) {
    const float speed = std::max(in.own.speed, 0.001f);
    float from = 0, before = in.own.lateral, slope = 0;
    bool first = true;
    for (size_t i = 0; i < offsets.size(); ++i) {
        const float length = in.nodes[i].distance - from;
        if (length < kLeastSegment * speed) continue;
        const float next = (offsets[i] - before) / length;
        if (std::fabs(next - slope) * speed > kSidewaysLimit * (first ? kFirstSwerve : length / speed)) return false;
        slope = next, from = in.nodes[i].distance, before = offsets[i], first = false;
    }
    return true;
}

}  // namespace

bool in_the_way(const OpponentBody& own, const Neighbour& n) {
    return !n.other_level && n.gap > -(bumpers(own, n) - (n.human ? kNearHuman : 0.0f));
}

namespace {

// In float: Windows computes parts of a double expression with 24 bits, the other systems do not.
float travelled(float speed, float accel, int plan_steps) {
    const float t = kPlanStep * float(plan_steps);
    if (accel < 0 && speed + accel * t < 0) return -0.5f * speed * speed / accel;  // stands by then
    return speed * t + 0.5f * accel * t * t;
}

float lateral_beside(const ActionInput& in, const Neighbour& n, float distance) {
    if (!n.traffic) return n.place.lateral;
    const auto it =
        std::find_if(in.nodes.begin(), in.nodes.end(), [&](const PathNode& node) { return node.distance >= distance; });
    return it == in.nodes.end() ? n.place.lateral : lateral_at(n, *it);
}

}  // namespace

// 0x457590, 0x4576b0: both cars as boxes on their ways. The original knows the way of the other car. Guess: the larger
// box of traffic grows in length and width.
std::optional<Contact> first_contact(const ActionInput& in, const std::vector<float>& offsets,
                                     std::optional<size_t> claimed) {
    std::optional<Contact> first;
    int until = kPlanSteps + 1;
    for (const Neighbour& n : in.others) {
        if (!in_the_way(in.own, n) || n.id == claimed) continue;
        const float grown = n.traffic ? kTrafficGrown : 1.0f;
        const float length = in.own.half_length + n.half_length * grown;
        const float width = in.own.half_width + n.half_width * grown;
        for (int i = 0; i < until; ++i) {
            const float own = travelled(in.own.speed, in.own.accel, i);
            const float other = n.gap + travelled(n.speed, n.accel, i);
            if (std::fabs(other - own) >= length) continue;
            const float lateral = lateral_beside(in, n, own) + n.side_speed * kPlanStep * float(i);
            if (std::fabs(lateral - offset_at(in, offsets, own)) >= width) continue;
            first = {n.id, i};
            until = i;
        }
    }
    return first;
}

namespace {

struct SideWay {
    std::vector<float> offsets;  // empty: the car stands beside the road
    bool squeezed = false;       // the edge of the road leaves less room than wanted
};

// 0x45c760: straight to the lane beside the car two nodes before it, then along beside it. Own rule: every car is
// taken to drive on for the two seconds, the original does that only for the player and for traffic.
SideWay beside_way(const ActionInput& in, const Neighbour& n, const Lane& lane) {
    if (n.place.outside() >= kBesideRoad) return {};
    const float out = distance_beside(in.own, n) + (lane.wide ? kWider : 0.0f);
    const float shift = lane.side == LaneSide::Left ? -out : out;
    const float room = in.own.half_width + kEdgeMargin;
    const auto between = [&](float wish, float left, float right) {
        return std::min(std::max(wish, left + room), right - room);
    };
    const float goal = between(n.place.lateral + shift, n.place.left, n.place.right);
    size_t before = 0;
    while (before < in.nodes.size() && in.nodes[before].distance < n.gap) ++before;
    const float ramp = before > 2 ? in.nodes[before - 3].distance : 0.0f;
    const float hold = n.gap + std::max(0.0f, n.speed) * kPlanSeconds;
    SideWay way;
    way.squeezed = goal != n.place.lateral + shift;
    way.offsets.reserve(in.nodes.size());
    float offset = goal;
    for (const PathNode& node : in.nodes) {
        if (node.distance < ramp)
            offset = in.own.lateral + (goal - in.own.lateral) * node.distance / ramp;
        else if (node.distance > hold)
            offset = toward(offset, 0.0f, kPerNode);
        else
            offset = n.traffic ? between(lateral_at(n, node) + shift, node.left, node.right) : goal;
        offset = node.keep_on_road(offset, in.own.half_width);
        way.offsets.push_back(offset);
    }
    return way;
}

// All drivable ways are driven at the speed of now (0x459b30 returns their average), so only the bonus tells them
// apart.
float score(const ActionInput& in, const PlannedWay& way) {
    return in.own.speed * (way.natural ? kNaturalBonus : 1.0f);
}

bool within_view(const OpponentBody& own, const Neighbour& n) {
    return in_the_way(own, n) && n.gap < std::max(kReachMinimum, kReachSeconds * own.speed);
}

// What plan_round remembers while it goes through the lanes.
struct Search {
    const ActionInput& in;
    std::optional<size_t> hit;  // by the way of now
    // Without offsets: none found.
    PlannedWay best;       // clear
    PlannedWay open_side;  // not clear, of the car in front

    bool consider(const Lane& lane, LaneKind kind) {
        PlannedWay way = try_lane(in, lane, kind);
        const bool clear = way.clear();
        if (clear) {
            // Of two equal ones the later one, that is the one round the closer car.
            if (best.offsets.empty() || score(in, way) >= score(in, best) - kSameScore) best = std::move(way);
        } else if (way.drivable && kind == LaneKind::Natural && lane.side != LaneSide::Line && !lane.wide &&
                   lane.car == hit) {
            open_side = std::move(way);
        }
        return clear;
    }
};

}  // namespace

const Neighbour* find_neighbour(const ActionInput& in, size_t id) {
    const auto it = std::find_if(in.others.begin(), in.others.end(), [&](const Neighbour& n) { return n.id == id; });
    return it == in.others.end() ? nullptr : &*it;
}

bool same_lane(const Lane& a, const Lane& b) {
    return a.side == b.side && (a.side == LaneSide::Line || a.car == b.car);
}

std::optional<size_t> PlannedWay::claimed() const {
    return natural && lane.side != LaneSide::Line ? std::optional<size_t>(lane.car) : std::nullopt;
}

LaneKind kind_of(const ActionInput& in, const Lane& lane) {
    const Neighbour* n = lane.side == LaneSide::Line ? nullptr : find_neighbour(in, lane.car);
    if (!n) return LaneKind::Plain;
    const Sides open = natural_sides(in.own, *n);
    return (lane.side == LaneSide::Left ? open.left_natural : open.right_natural) ? LaneKind::Natural : LaneKind::Plain;
}

// 0x45b050
PlannedWay try_lane(const ActionInput& in, const Lane& lane, LaneKind kind) {
    PlannedWay way;
    way.lane = lane;
    if (lane.side == LaneSide::Line) {
        way.offsets = drift_to(in, 0.0f, 0.0f);
    } else if (const Neighbour* n = find_neighbour(in, lane.car)) {
        SideWay side = beside_way(in, *n, lane);
        way.offsets = std::move(side.offsets);
        way.natural = kind == LaneKind::Natural && !side.squeezed;
    }
    way.drivable = !way.offsets.empty() && drivable(in, way.offsets);
    if (way.drivable) way.contact = first_contact(in, way.offsets, way.claimed());
    return way;
}

PlannedWay plan_round(const ActionInput& in, const Lane& now) {
    PlannedWay current = try_lane(in, now, kind_of(in, now));
    if (current.clear()) return current;
    Search search{in, current.contact ? std::optional<size_t>(current.contact->car) : std::nullopt, {}, {}};
    if (now.side != LaneSide::Line && search.consider({}, LaneKind::Plain)) return search.best;
    std::vector<const Neighbour*> cars;
    for (const Neighbour& n : in.others)
        if (within_view(in.own, n)) cars.push_back(&n);
    std::sort(cars.begin(), cars.end(), [](const Neighbour* a, const Neighbour* b) {
        return a->gap != b->gap ? a->gap > b->gap : a->id < b->id;
    });
    for (const Neighbour* n : cars) {
        const Sides open = natural_sides(in.own, *n);
        bool clear = false;
        for (const Lane& side : {Lane{LaneSide::Left, n->id}, Lane{LaneSide::Right, n->id}})
            if (!same_lane(side, now)) clear |= search.consider(side, kind_of(in, side));
        if (!clear && n->speed < 0)
            search.consider({open.right_natural ? LaneSide::Right : LaneSide::Left, n->id, true}, LaneKind::Natural);
    }
    if (!search.best.offsets.empty()) return search.best;
    if (search.open_side.contact && current.contact &&
        current.contact->step <= search.open_side.contact->step + kSameStep)
        return search.open_side;
    if (current.drivable) return current;
    return try_lane(in, {}, LaneKind::Plain);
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

bool side_fits(const OpponentBody& own, const Neighbour& n, LaneSide side) {
    const float need = beside(own, n) + kRoomBeside, lateral = n.place.lateral - own.lateral;
    return side == LaneSide::Left ? n.place.left <= lateral - need : lateral + need <= n.place.right;
}

}  // namespace nfsu
