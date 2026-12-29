#include "game/opponent_reactions.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

constexpr float kSlowest = 20.0f;  // m/s, neither action asks for less (0x6b76ac, 0x6b7610)

// IJustGotHit (0x4522a0)
constexpr float kAlongside = 2.8f;         // m the cars overlap at least to count as side by side (0x6b76a8)
constexpr float kSlowerThanHuman = 6.0f;   // m/s (0x6b76a0)
constexpr float kSlowerThanRacer = 0.1f;   // m/s (0x6b76a4)
constexpr float kEdgeBrakeSeconds = 0.2f;  // of full braking (0x6b769c)
constexpr float kEdgeSeconds = 1.0f;       // 0x6b75f0
constexpr float kRolling = 1.0f;           // m/s (0x6cc7bc)
constexpr float kNoDrift = 0.001f;         // m/s (0x6cc8bc)

// AvoidCross (0x452d20, 0x45d250)
constexpr float kLaneStep = 4.0f;       // m between the lanes it tries (0x6b7514)
constexpr float kAheadOfIt = 3.0f;      // m the other centre may be ahead when they meet (0x6b76c8)
constexpr float kFullSpeedFrom = 2.0f;  // s to the meeting (0x40000000 at 0x44da95)
constexpr float kKneeAt = kFullSpeedFrom / 3.0f;
constexpr float kKneeShare = 0.9f;    // of its speed (0x6b76cc)
constexpr float kLastShare = 0.999f;  // 0x6b76d0

// Does this one take the place of the best so far? The order is the odd one of the original.
bool counts_more(const Neighbour& n, const Neighbour& best) {
    if (n.human != best.human) return n.human;
    return (best.gap < 0 && n.gap > 0) || n.gap < best.gap;
}

// Share of the own speed, t seconds before the meeting (0x452ee6, table lookup 0x454f30).
float share_of_speed(float t) {
    if (t <= kKneeAt) return kKneeShare * t / kKneeAt;
    const float along = std::min((t - kKneeAt) / (kFullSpeedFrom - kKneeAt), 1.0f);
    return kKneeShare + (kLastShare - kKneeShare) * along;
}

}  // namespace

const Neighbour* find_hitter(const ActionInput& in) {
    const Neighbour* best = nullptr;
    for (const Neighbour& n : in.others)
        if (n.touches && (!best || counts_more(n, *best))) best = &n;
    return best;
}

bool leaves_road(const ActionInput& in) {
    return in.own.speed > kRolling && drifts_off(in);
}

bool drifts_off(const ActionInput& in) {
    if (in.nodes.empty()) return false;
    const PathNode& here = in.nodes.front();
    const float right = here.right - in.own.lateral, left = in.own.lateral - here.left;
    const float drift = in.own.side_speed;
    if (right < 0) return drift > 0;
    if (left < 0) return drift < 0;
    if (std::fabs(drift) <= kNoDrift) return false;
    return (drift > 0 ? right / drift : left / -drift) <= kEdgeSeconds;
}

std::optional<float> speed_after_hit(const ActionInput& in, const Neighbour& hitter) {
    const bool ahead = hitter.gap > 0;
    if (ahead && leaves_road(in)) return std::max(in.own.speed - in.own.braking * kEdgeBrakeSeconds, kSlowest);
    const float side_by_side = hitter.human ? bumpers(in.own, hitter) - kAlongside : 0.0f;
    if (hitter.gap > side_by_side) {
        const float slower = hitter.human ? kSlowerThanHuman : kSlowerThanRacer;
        return std::max(std::fabs(hitter.speed) - slower, kSlowest);
    }
    if (hitter.human && hitter.gap >= -side_by_side) return std::nullopt;
    return kFlatOut;
}

PlannedWay way_round_crossing(const ActionInput& in, const Lane& now, const Neighbour& crossing) {
    PlannedWay current = try_lane(in, now.side == LaneSide::Line ? now : Lane{}, LaneKind::Plain);
    if (current.clear() || in.nodes.empty()) return current;
    if (PlannedWay line = try_lane(in, {}, LaneKind::Plain); line.clear()) return line;
    const PathNode& here = in.nodes.front();
    const float behind_it = crossing.side_speed > 0 ? -1.0f : 1.0f;  // the side it comes from
    for (int i = 1;; ++i) {
        const float out = kLaneStep * float(i);
        if (-out <= here.left && out >= here.right) return current;
        for (const float offset : {behind_it * out, -behind_it * out}) {
            if (offset <= here.left || offset >= here.right) continue;
            Lane lane;
            lane.offset = offset;
            if (PlannedWay way = try_lane(in, lane, LaneKind::Plain); way.clear()) return way;
        }
    }
}

CrossingSpeed speed_at_crossing(const ActionInput& in, const Neighbour& crossing, int meet_step) {
    const float t = kPlanStep * float(meet_step);
    if (meet_step == 0) {
        if (crossing.gap <= 0) return {};
    } else {
        // The original adds the own acceleration here, although the speed is the other one minus the own one.
        const float closing = crossing.speed - in.own.speed + 0.5f * in.own.accel * t;
        if (crossing.gap + closing * t <= kAheadOfIt) return {kFlatOut, true};
    }
    return {std::max(in.own.speed * share_of_speed(t), kSlowest), false};
}

}  // namespace nfsu
