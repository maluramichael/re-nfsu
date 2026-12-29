#include "game/opponent_unstuck.h"

#include <cmath>
#include <numeric>

#include "game/opponent_reactions.h"

namespace nfsu {
namespace {

constexpr double kOpening = 12.0;         // s after the start (0x700a9c, 0x435ca0)
constexpr float kFarOut = 20.0f;          // m beyond the edge of the road (0x6b7690)
constexpr float kLeavingSlowly = 25.0f;   // m/s (0x6b7688)
constexpr float kTargetAside = 0.5f;      // cosine, 60 degrees (0x6b75f4)
constexpr float kNoseReach = 2.0f;        // m ahead of the nose, for a car that hardly moves (0x44e9c0)
constexpr float kHardlyMoves = 1.0f;      // m/s (0x6cc7bc)
constexpr float kTouchSeconds = 0.4f;     // 0x6b7680
constexpr float kTouchSpeed = 5.0f;       // m/s (0x6b7684)
constexpr float kOnItsWay = 0.9f;         // cosine, 26 degrees (0x6b767c)
constexpr float kAcrossTheRoad = 0.342f;  // cosine, 70 degrees (0x6b75f8)
constexpr double kReverseSeconds = 1.3;   // 0x6b7350
constexpr double kReverseLonger = 1.6;    // 0x6b7354
constexpr float kRests = 0.2f;            // m/s (0x6b7340)
constexpr double kSampleSeconds = 1.5;    // 0x6b7344

bool held(float touched_for, const OpponentBody& own) {
    return touched_for >= kTouchSeconds && std::fabs(own.forward_speed) <= kTouchSpeed;
}

// 0x44e9c0. A car that hardly moves counts by where its nose points to.
bool drives_off(const ActionInput& in) {
    if (in.own.forward_speed <= 0 || in.nodes.empty()) return false;
    if (in.own.forward_speed > kHardlyMoves) return leaves_road(in);
    const float across = in.own.facing.across;
    const float nose = in.own.lateral + (in.own.half_length + kNoseReach) * across;
    const PathNode& here = in.nodes.front();
    return (nose > here.right && across > 0) || (nose < here.left && across < 0);
}

}  // namespace

bool is_stuck(const ActionInput& in) {
    if (in.race_seconds <= kOpening) return false;
    if (in.own.outside >= kFarOut || held(in.own.front_touch, in.own)) return true;
    return in.own.forward_speed <= kLeavingSlowly && in.own.facing.target <= kTargetAside && drives_off(in);
}

bool is_free(const ActionInput& in) {
    return !held(in.own.front_touch, in.own) && in.own.facing.line >= kOnItsWay;
}

bool cannot_back_out(const ActionInput& in) {
    if (held(in.own.rear_touch, in.own)) return true;
    return in.own.forward_speed <= 0 && in.own.facing.road <= kAcrossTheRoad && drifts_off(in);
}

void LongRest::update(const ActionInput& in) {
    if (in.race_seconds < next_) return;
    next_ = in.race_seconds + kSampleSeconds;
    samples_[count_ % samples_.size()] = std::fabs(in.own.along);
    ++count_;
}

double LongRest::reverse_seconds(const OpponentBody& own) const {
    if (own.outside <= 0 || count_ < samples_.size()) return kReverseSeconds;
    const float mean = std::accumulate(samples_.begin(), samples_.end(), 0.0f) / float(samples_.size());
    return mean < kRests ? kReverseLonger : kReverseSeconds;
}

}  // namespace nfsu
