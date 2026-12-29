#pragma once
// What an opponent does when something happens to it: another racer touched it, a car comes out of a side street, or it
// lies on its side (Speed.exe 1.4: AIActionIJustGotHit 0x4522a0, AIActionAvoidCrossTraffic 0x452d20,
// AIActionAccidentRecovery 0x452710). When these actions start and end stands in game/opponent_actions.h.
#include <optional>

#include "game/opponent_ways.h"

namespace nfsu {

inline constexpr float kFlatOut = 1000.0f;  // m/s, a wish without a limit (0x6cc844)

// The racer that touches the opponent (0x44ed70): the player before all others, then one ahead or the farther behind.
[[nodiscard]] const Neighbour* find_hitter(const ActionInput& in);
// Speed to get away from it. Without a value: the speed of the road.
[[nodiscard]] std::optional<float> speed_after_hit(const ActionInput& in, const Neighbour& hitter);
// 0x44e9c0: would the car be off the road within a second?
[[nodiscard]] bool leaves_road(const ActionInput& in);
// The same without asking whether it drives forwards.
[[nodiscard]] bool drifts_off(const ActionInput& in);

// 0x45d250: the lane of now, the line, then lanes 4, 8, 12 m beside the line. Without a clear one the lane of now.
[[nodiscard]] PlannedWay way_round_crossing(const ActionInput& in, const Lane& now, const Neighbour& crossing);
struct CrossingSpeed {
    float speed = kFlatOut;
    bool nitrous = false;
};
// Through in front of the crossing car, or slower. meet_step: of the plan, when the two would meet.
[[nodiscard]] CrossingSpeed speed_at_crossing(const ActionInput& in, const Neighbour& crossing, int meet_step);

}  // namespace nfsu
