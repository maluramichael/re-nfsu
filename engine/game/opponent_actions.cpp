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

constexpr float kFast = 20.0f;           // m/s, a car this fast is passed on its open side only (0x700674)

// Draft (0x450480)
constexpr float kDraftGap = 6.0f;      // m between the centres (0x6b7628)
constexpr float kDraftSlower = 20.0f;  // (0x6b7620)

// 0x4569b0. As in the original the speed is the one of the other car minus the own one, so it takes a stronger
// acceleration to come within reach: out of a corner, or when the car ahead brakes.
bool within_reach(const OpponentBody& own, const Neighbour& n) {
    const float gain = n.speed - own.speed + 0.5f * kPassReach * (own.accel - n.accel);
    return n.gap < kPassReach * gain;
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
