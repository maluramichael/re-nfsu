#include "game/opponent_actions.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "game/opponent_reactions.h"
#include "game/rubber_band.h"

namespace nfsu {
namespace {

// Ranks (0x44d8b0): an action only replaces one of a lower rank.
constexpr int kDriveRank = 0;
constexpr int kDraftRank = 100;
constexpr int kPassRank = 200;
constexpr int kAvoidRank = 300;
constexpr int kHitRank = 400;
constexpr int kCrossRank = 400;
constexpr int kAccidentRank = 500;
constexpr int kUnstuckRank = 500;
constexpr std::array<int, 3> kBlockRank{200, 200, 400};  // by aggression class (0x77a330)

// Block (0x450ec0, 0x451230)
constexpr double kOpening = 12.0;            // s after the start (0x700a9c, 0x435ca0)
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
constexpr float kPassNitrous = 5.0f;     // m/s: at most this difference of the speeds (0x6cc954)

// Avoid (0x44f8a0, 0x44faf0, 0x44fb30)
constexpr double kAvoidSeconds = 2.0;     // 0x6b760c
constexpr float kAvoidWhileNear = 4.0f;   // s to the car it goes past (0x6b760c + 0x7006ec)
constexpr float kAvoidDelay = 0.3f;       // s (0x6cc7b4)
constexpr float kSameSpeed = 0.01f;       // m/s (0x6cc79c)
constexpr float kNearCar = 10.0f;         // m (0x6cca94)
constexpr float kCreeping = 10.0f;        // m/s: slower than this it leaves the line for a standing car (0x6cca94)
constexpr float kCarStands = 5.0f;        // m/s (0x6cc954)
constexpr float kEdgeBelow = 20.0f;       // m/s: up to here it squeezes along the edge without a clear way (0x6b7610)
constexpr float kBrakeBeside = 1.0f;      // m between the cars (0x6cc7bc)
constexpr float kBrakeSlower = 0.1f;      // m/s slower than the car ahead (0x6b7618)
constexpr float kBrakeHumanAhead = 0.1f;  // s (0x6b7614)
constexpr float kTrafficSlowest = 20.0f;  // m/s: it never brakes further for traffic (0x6b7610)

constexpr double kOverlooked = 1.0;  // s until it looks again at a car it did not notice (0x6b734c)
constexpr double kBackToLine = 3.0;  // s on the lane beside a car before it looks for the line (0x6b7624)

// Draft (0x450480)
constexpr float kDraftGap = 6.0f;      // m between the centres (0x6b7628)
constexpr float kDraftSlower = 20.0f;  // (0x6b7620)

// Accident (0x452630, 0x4526d0, 0x452710)
constexpr float kTilted = 0.707f;         // z of the axis through the roof, 45 degrees (0x6b76b0)
constexpr double kAccidentSeconds = 5.0;  // 0x6b76b4

// GetUnstuck (0x451b00, 0x452070)
constexpr double kUnstuckAgain = 6.0;  // s from one start to the next (0x6b7358, 0x462aa0)
constexpr double kUnstuckMost = 5.0;   // s (0x6b75c0)

bool lies(const OpponentBody& own) {
    return own.wheels_on_ground < 2 && own.upright <= kTilted;
}

bool stands_again(const OpponentBody& own) {
    return own.wheels_on_ground == 4 && own.upright > kTilted;
}

// 0x4569b0. As in the original the speed is the one of the other car minus the own one, so it takes a stronger
// acceleration to come within reach: out of a corner, or when the car ahead brakes.
bool within_reach(const OpponentBody& own, const Neighbour& n) {
    const float gain = n.speed - own.speed + 0.5f * kPassReach * (own.accel - n.accel);
    return n.gap < kPassReach * gain;
}

// Both nearly stand: it goes round without braking.
bool creeps_up(const OpponentBody& own, const Neighbour& threat) {
    return own.speed < kCreeping && std::fabs(threat.speed) < kCarStands;
}

// 0x44fb30 with 0x44e850: without a clear way it falls back behind the car ahead.
float speed_behind(const OpponentBody& own, const Neighbour& threat) {
    const float soon = threat.gap + kBrakeHumanAhead * (threat.speed - own.speed);
    const bool ahead = threat.human ? soon >= 0.5f * own.half_length : threat.gap > 0;
    if (!ahead || std::fabs(threat.place.lateral - own.lateral) >= beside(own, threat) + kBrakeBeside)
        return OpponentActions::kNoLimit;
    return std::max(std::fabs(threat.speed) - kBrakeSlower, threat.traffic ? kTrafficSlowest : 0.0f);
}

}  // namespace

int OpponentActions::block_rank() const {
    return kBlockRank[size_t(std::clamp(who_.aggression, 0, 2))];
}

int OpponentActions::rank() const {
    switch (action_) {
        case OpponentAction::Drive:
            return kDriveRank;
        case OpponentAction::Draft:
            return kDraftRank;
        case OpponentAction::Pass:
            return kPassRank;
        case OpponentAction::Avoid:
            return kAvoidRank;
        case OpponentAction::JustGotHit:
            return kHitRank;
        case OpponentAction::AvoidCross:
            return kCrossRank;
        case OpponentAction::Accident:
            return kAccidentRank;
        case OpponentAction::GetUnstuck:
            return kUnstuckRank;
        case OpponentAction::Block:
            return block_rank();
    }
    return kDriveRank;
}

void OpponentActions::reset() {
    start(OpponentAction::Drive, 0);
    lane_ = {};
    claimed_.reset();
    overlooked_.reset();
    gave_up_ = false;
}

void OpponentActions::start(OpponentAction action, size_t target) {
    if (action_ == OpponentAction::AvoidCross) lane_ = {};  // 0x453060
    action_ = action;
    target_ = target;
    clock_ = 0;
}

const Neighbour* OpponentActions::target(const ActionInput& in) const {
    return find_neighbour(in, target_);
}

// 0x462740: a chance by skill in every frame. A car it misses is left out for a second.
bool OpponentActions::notices(const ActionInput& in, size_t car) {
    if (overlooked_ && in.race_seconds - overlooked_at_ >= kOverlooked) overlooked_.reset();
    if (overlooked_ == car) return false;
    if (next_random(random_) < who_.attention) return true;
    overlooked_ = car;
    overlooked_at_ = in.race_seconds;
    return false;
}

// 0x45bfb0
std::vector<float> OpponentActions::take(const ActionInput& in, PlannedWay way) {
    lane_ = way.lane;
    const Neighbour* beside = way.claimed() ? find_neighbour(in, lane_.car) : nullptr;
    claimed_ = beside && side_fits(in.own, *beside, lane_.side) ? way.claimed() : std::nullopt;
    return std::move(way.offsets);
}

// 0x450ec0. Only the nearest racer behind counts, and only from 10 m/s on. The gap is negative and has both half
// lengths on top, as in the original.
const Neighbour* OpponentActions::find_block(const ActionInput& in) const {
    if (who_.aggression < 0 || in.race_seconds <= kOpening) return nullptr;
    const Neighbour* follower = nullptr;
    for (const Neighbour& n : in.others) {
        if (n.traffic || n.other_level || n.gap >= 0 || n.speed < kBlockMinSpeed) continue;
        if (!follower || n.gap > follower->gap) follower = &n;
    }
    if (!follower || follower->place.outside() >= 0) return nullptr;
    const float gap = follower->gap - bumpers(in.own, *follower);
    const float closing = follower->speed - in.own.speed;
    if (gap <= -kBlockReach || closing <= -kBlockLosing) return nullptr;
    const bool soon = closing > 0.001f && -gap / closing <= (follower->human ? kBlockSecondsHuman : kBlockSecondsRival);
    return soon || (follower->human && gap > -kBlockNearHuman) ? follower : nullptr;
}

// 0x45bae0: the way of now, the line when one of the two is fast, the side the target leaves open, the other one.
std::optional<PlannedWay> OpponentActions::plan(const ActionInput& in, const Neighbour& passed) const {
    const bool fast = passed.speed > kFast || in.own.speed > kFast;
    const LaneSide open = natural_sides(in.own, passed).left_natural ? LaneSide::Left : LaneSide::Right;
    std::vector<Lane> lanes;
    if (lane_.side != LaneSide::Line && lane_.car == passed.id) lanes.push_back(lane_);
    if (fast) lanes.push_back({});
    for (const LaneSide side : {open, open == LaneSide::Left ? LaneSide::Right : LaneSide::Left})
        if (fast || side_fits(in.own, passed, side)) lanes.push_back({side, passed.id});
    for (const Lane& lane : lanes) {
        PlannedWay way = try_lane(in, lane, kind_of(in, lane));
        if (way.clear()) return way;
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
        const std::optional<PlannedWay> way = plan(in, *n);
        if (!way) continue;
        const bool tight = way->lane.side != LaneSide::Line && kind_of(in, way->lane) != LaneKind::Natural;
        if (n->speed > kFast && tight) continue;  // 0x450b40
        if (action_ != OpponentAction::Pass && !notices(in, n->id)) return false;
        const bool goes_on = action_ == OpponentAction::Pass && target_ == n->id && same_lane(lane_, way->lane);
        if (!goes_on) start(OpponentAction::Pass, n->id);
        take(in, *way);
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
    if (clock_ >= kPassSeconds || (clock_ >= kPassMinimum && behind)) start(OpponentAction::Drive, 0);
}

std::optional<Contact> OpponentActions::contact_ahead(const ActionInput& in) const {
    std::vector<float> way;
    way.reserve(in.nodes.size());
    for (const PathNode& n : in.nodes) way.push_back(n.offset);
    return first_contact(in, way, claimed_);
}

// 0x44f8a0
std::optional<size_t> OpponentActions::find_avoid(const ActionInput& in) const {
    if (const std::optional<Contact> hit = contact_ahead(in)) return hit->car;
    const Neighbour* beside = lane_.side == LaneSide::Line ? nullptr : find_neighbour(in, lane_.car);
    if (!beside || !in_the_way(in.own, *beside)) return std::nullopt;
    // As in the original the speed is the one of the other car minus the own one: a slower car ahead always counts.
    const float faster = beside->speed - in.own.speed;
    const bool near = std::fabs(faster) <= kSameSpeed ? std::fabs(beside->gap) < kNearCar
                                                      : beside->gap / faster + kAvoidDelay <= kAvoidWhileNear;
    return near ? std::optional<size_t>(beside->id) : std::nullopt;
}

// It lasts a second longer when it starts with a clear way: the original hands over that flag as the time (0x44db43).
bool OpponentActions::start_avoid(const ActionInput& in) {
    const std::optional<size_t> car = find_avoid(in);
    if (!car || !notices(in, *car)) return false;
    PlannedWay way = plan_round(in, lane_);
    start(OpponentAction::Avoid, *car);
    avoid_seconds_ = kAvoidSeconds + (way.clear() ? 1.0 : 0.0);
    take(in, std::move(way));
    return true;
}

// 0x452bf0. The street counts, not the car: that may be gone or come out of another street by now.
bool OpponentActions::follow_crossing(const ActionInput& in) {
    street_end_ -= in.own.speed * in.dt;
    if (street_end_ < -in.own.half_length) return false;
    if (const std::optional<Contact> hit = contact_ahead(in)) target_ = hit->car, meet_step_ = hit->step;
    return true;
}

// 0x44ed70, 0x452b40. Neither asks whether the driver notices the car.
bool OpponentActions::react(const ActionInput& in) {
    if (rank() < kHitRank) {
        if (const Neighbour* hitter = find_hitter(in)) {
            start(OpponentAction::JustGotHit, hitter->id);
            return true;
        }
    }
    if (rank() >= kCrossRank) return false;
    const std::optional<Contact> hit = contact_ahead(in);
    if (!hit) return false;
    const Neighbour* crossing = find_neighbour(in, hit->car);
    if (!crossing || !crossing->side_street_end) return false;
    start(OpponentAction::AvoidCross, hit->car);
    street_end_ = *crossing->side_street_end;
    meet_step_ = hit->step;
    return true;
}

// 0x451b00. Asked before all others, and it also takes the place of Accident.
bool OpponentActions::start_unstuck(const ActionInput& in) {
    if (action_ == OpponentAction::GetUnstuck || rank() > kUnstuckRank) return false;
    if (unstuck_at_ && in.race_seconds - *unstuck_at_ <= kUnstuckAgain) return false;
    if (!is_stuck(in)) return false;
    start(OpponentAction::GetUnstuck, 0);
    unstuck_at_ = in.race_seconds;
    reverse_seconds_ = rest_.reverse_seconds(in.own);
    lane_ = {};  // 0x44c250
    claimed_.reset();
    gave_up_ = false;
    return true;
}

void OpponentActions::end_action(const ActionInput& in) {
    switch (action_) {
        case OpponentAction::Avoid:
            if (clock_ > avoid_seconds_) start(OpponentAction::Drive, 0);
            break;
        case OpponentAction::Block:
            if (!find_block(in)) start(OpponentAction::Drive, 0);
            break;
        case OpponentAction::Pass:
            if (target(in))
                end_pass(in);
            else
                start(OpponentAction::Draft, 0);  // the only way into it (0x450bb0, 0x44bbd0)
            break;
        case OpponentAction::JustGotHit:
            if (!find_hitter(in)) start(OpponentAction::Drive, 0);  // 0x452270
            break;
        case OpponentAction::AvoidCross:
            if (!follow_crossing(in)) start(OpponentAction::Drive, 0);
            break;
        case OpponentAction::Accident:
            gave_up_ = clock_ >= kAccidentSeconds;
            if (stands_again(in.own)) start(OpponentAction::Drive, 0), gave_up_ = false;
            break;
        case OpponentAction::GetUnstuck:
            if (clock_ >= kUnstuckMost || (clock_ >= reverse_seconds_ && (is_free(in) || cannot_back_out(in))))
                start(OpponentAction::Drive, 0);
            break;
        case OpponentAction::Drive:
        case OpponentAction::Draft:
            break;
    }
}

void OpponentActions::choose(const ActionInput& in) {
    end_action(in);
    if (start_unstuck(in) || react(in)) return;
    if (action_ != OpponentAction::Avoid && rank() <= kAvoidRank && start_avoid(in)) return;
    if (kAccidentRank > rank() && lies(in.own))
        start(OpponentAction::Accident, 0);
    else if (block_rank() > rank() && find_block(in))
        start(OpponentAction::Block, 0);
    else if (kPassRank > rank())
        find_pass(in);
}

// 0x4522a0: away from the car that touches it.
OpponentActions::Order OpponentActions::after_hit(const ActionInput& in) {
    const Neighbour* hitter = target(in);
    Order order;
    if (!hitter) {
        order.offsets = take(in, plan_round(in, lane_));
        return order;
    }
    const Lane away{hitter->place.lateral > in.own.lateral ? LaneSide::Left : LaneSide::Right, hitter->id};
    PlannedWay way = try_lane(in, away, kind_of(in, away));
    order.offsets = take(in, way.offsets.empty() ? try_lane(in, {}, LaneKind::Plain) : std::move(way));
    order.speed = speed_after_hit(in, *hitter);
    return order;
}

// 0x452d20: behind the crossing car, in front of it, or slower.
OpponentActions::Order OpponentActions::at_crossing(const ActionInput& in) {
    const Neighbour* crossing = target(in);
    Order order;
    order.speed = kFlatOut;
    if (!crossing) {
        order.offsets = take(in, try_lane(in, {}, LaneKind::Plain));
        return order;
    }
    PlannedWay way = way_round_crossing(in, lane_, *crossing);
    if (!way.clear()) {
        const CrossingSpeed through = speed_at_crossing(in, *crossing, meet_step_);
        order.speed = through.speed;
        order.nitrous = through.nitrous;
    }
    order.offsets = take(in, std::move(way));
    return order;
}

// 0x44fb30, the choice of the way.
PlannedWay OpponentActions::go_round(const ActionInput& in, const Neighbour* threat) {
    // In the opening it only leaves its lane for the player.
    if (in.race_seconds <= kOpening && !(threat && threat->human)) return try_lane(in, lane_, LaneKind::Plain);
    Lane from = lane_;
    if (from.side == LaneSide::Line && threat && creeps_up(in.own, *threat))
        from = {side_fits(in.own, *threat, LaneSide::Left) ? LaneSide::Left : LaneSide::Right, threat->id};
    PlannedWay way = plan_round(in, from);
    if (way.clear() || in.own.speed > kEdgeBelow) return way;
    way = {};
    way.offsets = drift_to_edge(in);
    way.drivable = true;
    return way;
}

// 0x44fb30
OpponentActions::Order OpponentActions::avoid(const ActionInput& in) {
    const Neighbour* threat = target(in);
    PlannedWay way = go_round(in, threat);
    Order order;
    if (!way.clear() && threat && !creeps_up(in.own, *threat)) order.speed_limit = speed_behind(in.own, *threat);
    order.offsets = take(in, std::move(way));
    return order;
}

// 0x451230: onto the lane of the car behind.
OpponentActions::Order OpponentActions::block(const ActionInput& in) {
    const Neighbour* follower = find_block(in);
    lane_ = {};
    claimed_.reset();
    Order order;
    order.offsets = drift_to(in, follower ? follower->place.lateral : 0.0f, kBlockMargin);
    return order;
}

// 0x450bb0: the planner looks again in every frame, past the target it goes back to the line.
OpponentActions::Order OpponentActions::pass(const ActionInput& in) {
    const Neighbour* passed = target(in);
    Order order;
    if (passed && passed->gap > 0) {
        // 0x44f6c0, whether there is a shot decides the car
        order.nitrous = std::fabs(passed->speed - in.own.speed) <= kPassNitrous;
        if (std::optional<PlannedWay> way = plan(in, *passed)) {
            order.offsets = take(in, std::move(*way));
            return order;
        }
    }
    order.offsets = take(in, try_lane(in, {}, LaneKind::Plain));
    return order;
}

// 0x4501c0: stays beside the car until the line is free.
std::vector<float> OpponentActions::keep_lane(const ActionInput& in) {
    if (lane_.side == LaneSide::Line) return {};
    PlannedWay line = try_lane(in, {}, LaneKind::Plain);
    if (!find_neighbour(in, lane_.car) || (clock_ >= kBackToLine && line.clear())) return take(in, std::move(line));
    PlannedWay beside = try_lane(in, lane_, LaneKind::Plain);
    return take(in, beside.offsets.empty() ? std::move(line) : std::move(beside));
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
    rest_.update(in);
    choose(in);
    Order order;
    switch (action_) {
        case OpponentAction::Block:
            return block(in);
        case OpponentAction::Pass:
            return pass(in);
        case OpponentAction::Avoid:
            return avoid(in);
        case OpponentAction::JustGotHit:
            return after_hit(in);
        case OpponentAction::AvoidCross:
            return at_crossing(in);
        case OpponentAction::Accident:  // stops on the line (0x452710)
            order.speed = 0.0f;
            lane_ = {};
            break;
        case OpponentAction::GetUnstuck:  // the path leads back to the line by itself
            order.speed = kReverseSpeed;
            return order;
        case OpponentAction::Draft:
            order = draft(in);
            lane_ = {};
            break;
        case OpponentAction::Drive:
            order.offsets = keep_lane(in);
            break;
    }
    if (action_ != before && order.offsets.empty()) order.offsets = drift_to(in, 0.0f, 0.0f);
    return order;
}

}  // namespace nfsu
