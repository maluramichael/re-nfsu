#include "game/opponent_actions.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace nfsu {
namespace {

// Ranks (0x44d8b0): an action only replaces one of a lower rank.
constexpr int kDriveRank = 0;
constexpr int kDraftRank = 100;
constexpr int kPassRank = 200;
constexpr int kAvoidRank = 300;
constexpr std::array<int, 3> kBlockRank{200, 200, 400};  // by aggression class (0x77a330)

constexpr float kOnTheLine = 2.0f;  // m: closer to the line a way starts on it (0x6b74e4)
constexpr float kPerNode = 1.0f;    // m a way moves sideways from node to node (0x700638, 0x6b7650)

// Block (0x450ec0, 0x451230)
constexpr double kBlockAfter = 12.0;         // s after the start (0x700a9c, 0x435ca0)
constexpr float kBlockMinSpeed = 10.0f;      // m/s of the car behind (0x6b7648)
constexpr float kBlockReach = 50.0f;         // m (0x6b7644)
constexpr float kBlockLosing = 5.0f;         // m/s: a car that falls back this fast is let go (0x6b7640)
constexpr float kBlockNearHuman = 35.0f;     // m: the player is blocked here without closing in (0x6b763c)
constexpr float kBlockSecondsHuman = 30.0f;  // s until it would be alongside (0x6b7634)
constexpr float kBlockSecondsRival = 2.0f;   // (0x6b7638)
constexpr float kBlockMargin = 1.0f;         // m to the edge of the road (0x7061e8)

// Pass (0x450730, 0x4508f0, 0x450bb0)
constexpr double kPassAfter = 5.0;       // s after the start (0x6cc954)
constexpr float kPassReach = 3.0f;       // s (0x7006f0)
constexpr float kPassSeconds = 5.0f;     // an action lasts so long (0x6b75ac)
constexpr float kPassMinimum = 3.0f;     // s (0x6b7630)
constexpr float kPassDoneAfter = 10.0f;  // m between the bumpers (0x6b762c)

// Way past a car (0x45bae0, 0x45c0d0, 0x45c760, 0x45cea0)
constexpr float kFast = 20.0f;           // m/s (0x700674)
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

// Draft (0x450480)
constexpr float kDraftGap = 6.0f;      // m between the centres (0x6b7628)
constexpr float kDraftSlower = 20.0f;  // (0x6b7620)

float toward(float from, float to, float step) {
    return from + std::clamp(to - from, -step, step);
}

float way_start(const OpponentBody& own) {
    return std::fabs(own.lateral) < kOnTheLine ? 0.0f : own.lateral;
}

// 0x45c370: from node to node 1 m closer to the goal.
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

float bumpers(const OpponentBody& own, const Neighbour& n) {
    return own.half_length + n.half_length;
}

float beside(const OpponentBody& own, const Neighbour& n) {
    return own.half_width + n.half_width;
}

// 0x4569b0. As in the original the speed is the one of the other car minus the own one, so it takes a stronger
// acceleration to come within reach: out of a corner, or when the car ahead brakes.
bool within_reach(const OpponentBody& own, const Neighbour& n) {
    const float gain = n.speed - own.speed + 0.5f * kPassReach * (own.accel - n.accel);
    return n.gap < kPassReach * gain;
}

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

struct Sides {
    bool left_natural = false;
    bool right_natural = false;
};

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

// 0x45b9f0: at low speed a side needs room for both cars.
bool side_fits(const OpponentBody& own, const Neighbour& n, bool left) {
    const float need = beside(own, n) + kRoomBeside, lateral = n.place.lateral - own.lateral;
    return left ? n.place.left <= lateral - need : lateral + need <= n.place.right;
}

}  // namespace

int OpponentActions::block_rank() const {
    return kBlockRank[size_t(std::clamp(aggression_, 0, 2))];
}

int OpponentActions::rank() const {
    switch (action_) {
        case OpponentAction::Drive:
            return kDriveRank;
        case OpponentAction::Draft:
            return kDraftRank;
        case OpponentAction::Pass:
            return kPassRank;
        case OpponentAction::Block:
            return block_rank();
    }
    return kDriveRank;
}

bool OpponentActions::gives_way_to_avoid() const {
    return rank() < kAvoidRank;
}

void OpponentActions::reset() {
    start(OpponentAction::Drive, 0);
    way_ = Way::Line;
}

std::vector<float> OpponentActions::stop(const ActionInput& in) {
    reset();
    return drift_to(in, 0.0f, 0.0f);
}

void OpponentActions::start(OpponentAction action, size_t target) {
    action_ = action;
    target_ = target;
    clock_ = 0;
}

const Neighbour* OpponentActions::target(const ActionInput& in) const {
    const auto it =
        std::find_if(in.others.begin(), in.others.end(), [&](const Neighbour& n) { return n.id == target_; });
    return it == in.others.end() ? nullptr : &*it;
}

// 0x450ec0. Only the nearest racer behind counts, and only from 10 m/s on. The gap is negative and has both half
// lengths on top, as in the original.
const Neighbour* OpponentActions::find_block(const ActionInput& in) const {
    if (aggression_ < 0 || in.race_seconds <= kBlockAfter) return nullptr;
    const Neighbour* follower = nullptr;
    for (const Neighbour& n : in.others)
        if (n.gap < 0 && !n.other_level && n.speed >= kBlockMinSpeed && (!follower || n.gap > follower->gap))
            follower = &n;
    if (!follower || follower->place.outside() >= 0) return nullptr;
    const float gap = follower->gap - bumpers(in.own, *follower);
    const float closing = follower->speed - in.own.speed;
    if (gap <= -kBlockReach || closing <= -kBlockLosing) return nullptr;
    const bool soon = closing > 0.001f && -gap / closing <= (follower->human ? kBlockSecondsHuman : kBlockSecondsRival);
    return soon || (follower->human && gap > -kBlockNearHuman) ? follower : nullptr;
}

// 0x45bae0: the way of now, the line when one of the two is fast, the side the target leaves open, the other one.
std::optional<OpponentActions::Plan> OpponentActions::plan(const ActionInput& in, const Neighbour& passed) const {
    const bool fast = passed.speed > kFast || in.own.speed > kFast;
    const Sides natural = natural_sides(in.own, passed);
    const Way open = natural.left_natural ? Way::Left : Way::Right;
    const bool same_target = action_ == OpponentAction::Pass && target_ == passed.id;
    std::vector<Way> ways;
    if (same_target && way_ != Way::Line) ways.push_back(way_);
    if (fast) ways.push_back(Way::Line);
    for (const Way side : {open, open == Way::Left ? Way::Right : Way::Left})
        if (fast || side_fits(in.own, passed, side == Way::Left)) ways.push_back(side);
    for (const Way way : ways) {
        const bool left = way == Way::Left;
        Plan p{way, way != Way::Line && (left ? natural.left_natural : natural.right_natural),
               way == Way::Line ? drift_to(in, 0.0f, 0.0f) : beside_way(in, passed, left)};
        if (drivable(in, p.offsets) && free_of_contact(in, p.offsets)) return p;
    }
    return std::nullopt;
}

bool OpponentActions::find_pass(const ActionInput& in) {
    if (in.race_seconds <= kPassAfter) return false;
    std::vector<const Neighbour*> ahead;
    for (const Neighbour& n : in.others)
        if (n.gap > 0 && !n.other_level) ahead.push_back(&n);
    std::sort(ahead.begin(), ahead.end(), [](const Neighbour* a, const Neighbour* b) {
        return a->gap != b->gap ? a->gap > b->gap : a->id < b->id;
    });
    for (const Neighbour* n : ahead) {
        // The difference has its sign in the original: a car far to the left is never too far.
        if (n->place.lateral - in.own.lateral >= 2.0f * n->gap || !within_reach(in.own, *n)) continue;
        const std::optional<Plan> p = plan(in, *n);
        // 0x450b40
        if (!p || (n->speed > kFast && p->way != Way::Line && !p->natural)) continue;
        const bool goes_on = action_ == OpponentAction::Pass && target_ == n->id && way_ == p->way;
        if (!goes_on) start(OpponentAction::Pass, n->id);
        way_ = p->way;
        return true;
    }
    return false;
}

// 0x4508f0
void OpponentActions::end_pass(const ActionInput& in) {
    const Neighbour* passed = target(in);
    const bool farthest = passed && std::none_of(in.others.begin(), in.others.end(), [&](const Neighbour& n) {
                              return !n.other_level && n.gap > 0 && n.gap > passed->gap;
                          });
    if (passed && !farthest) find_pass(in);
    passed = target(in);
    const bool behind = passed && passed->gap < -(bumpers(in.own, *passed) + kPassDoneAfter);
    if (clock_ >= kPassSeconds || (clock_ >= kPassMinimum && behind)) reset();
}

void OpponentActions::choose(const ActionInput& in) {
    if (in.avoiding && gives_way_to_avoid()) reset();
    if (action_ == OpponentAction::Block && !find_block(in)) reset();
    if (action_ == OpponentAction::Pass) {
        if (target(in))
            end_pass(in);
        else
            start(OpponentAction::Draft, 0);  // the only way into it (0x450bb0, 0x44bbd0)
    }
    const int least = std::max(rank(), in.avoiding ? kAvoidRank : 0);
    if (block_rank() > least && find_block(in))
        start(OpponentAction::Block, 0);
    else if (kPassRank > least)
        find_pass(in);
}

// 0x451230: onto the lane of the car behind.
OpponentActions::Order OpponentActions::block(const ActionInput& in) const {
    const Neighbour* follower = find_block(in);
    return {drift_to(in, follower ? follower->place.lateral : 0.0f, kBlockMargin)};
}

// 0x450bb0: the planner looks again in every frame, past the target it goes back to the line.
OpponentActions::Order OpponentActions::pass(const ActionInput& in) {
    const Neighbour* passed = target(in);
    if (passed && passed->gap > 0) {
        if (std::optional<Plan> p = plan(in, *passed)) {
            way_ = p->way;
            return {std::move(p->offsets)};
        }
    }
    way_ = Way::Line;
    return {drift_to(in, 0.0f, 0.0f)};
}

// 0x450480: stays on the line and falls back from a bumper right ahead.
OpponentActions::Order OpponentActions::draft(const ActionInput& in) {
    const Neighbour* lead = nullptr;
    for (const Neighbour& n : in.others)
        if (n.gap > 0 && !n.other_level && (!lead || n.gap < lead->gap)) lead = &n;
    Order order;
    if (lead && lead->gap < kDraftGap && std::fabs(lead->place.lateral - in.own.lateral) < beside(in.own, *lead))
        order.speed_limit = std::max(0.0f, lead->speed - (kDraftSlower - lead->gap));
    return order;
}

OpponentActions::Order OpponentActions::update(const ActionInput& in) {
    const OpponentAction before = action_;
    clock_ += in.dt;
    choose(in);
    Order order;
    switch (action_) {
        case OpponentAction::Block:
            return block(in);
        case OpponentAction::Pass:
            return pass(in);
        case OpponentAction::Draft:
            order = draft(in);
            break;
        case OpponentAction::Drive:
            break;
    }
    if (action_ != before) order.offsets = drift_to(in, 0.0f, 0.0f);
    return order;
}

}  // namespace nfsu
