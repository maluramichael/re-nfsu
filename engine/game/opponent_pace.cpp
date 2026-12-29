#include "game/opponent_pace.h"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/xorshift.h"

namespace nfsu {
namespace {

constexpr float kNearRoute = 100.0f;  // m along the route, own value: nodes further off are another part of the lap

// Gains of the controller, the same for throttle and brake (0x700528, 0x700544, 0x700560, 0x70057c, 0x700598,
// 0x7005b4).
constexpr float kProportional = 0.1f;
constexpr float kIntegral = 0.02f;
constexpr float kDerivative = 0.02f;
constexpr float kIntegralFrames = 30.0f;  // controller +0x78
constexpr float kMostSlope = 2.0f;        // 0x700524
constexpr float kBrakeAbove = 2.0f;       // m/s too fast before the brake is touched at all (0x6b74a8)
constexpr float kCrawl = 5.0f;            // m/s: below it full pedals or none (0x6b74a4)
constexpr float kCrawlBand = 1.0f;        // m/s
constexpr float kStandStill = 2.0f;       // m/s: a wanted speed below it means stop (0x6ccc00)

// Most change of the pedal in one frame over the speed 0 to 160 m/s (0x70617c with the values at 0x7004f4).
constexpr float kRateSpeed = 160.0f;
constexpr std::array<float, 10> kRate{1.0f, 0.5f, 0.25f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f, 0.2f};

float pedal_rate(float speed) {
    const float x = std::clamp(speed / kRateSpeed, 0.0f, 1.0f) * float(kRate.size() - 1);
    const size_t i = std::min(size_t(x), kRate.size() - 2);
    return kRate[i] + (kRate[i + 1] - kRate[i]) * (x - float(i));
}

}  // namespace

RoadPace::RoadPace(const RoadNetwork& roads, const Route& route, int line) : route_(route) {
    const int side = route.reverse() ? 1 : 0;
    line = std::clamp(line, 0, kRacingLines - 1);
    const size_t slot = size_t(side * kRacingLines + line);
    for (const RoadSection& s : roads.sections) {
        if (!s.racing_line[slot] || s.nodes.empty()) continue;
        const size_t first = nodes_.size();
        for (const RoadNode& n : s.nodes) {
            Node out;
            out.position = n.line_point(side, line);
            out.distance = route.reverse() ? route.length() - n.route_distance : n.route_distance;
            out.speed = n.line_speed[slot] ? float(n.line_speed[slot]) : kDefaultSpeed;
            out.first = first;
            out.last = first + s.nodes.size() - 1;
            nodes_.push_back(out);
        }
    }
}

float RoadPace::speed(Vec3 car, float distance, int shift) const {
    const Node* closest = nullptr;
    float best = 0;
    for (const Node& n : nodes_) {
        if (std::fabs(route_.wrap_distance(n.distance, distance)) > kNearRoute) continue;
        const Vec3 d = n.position - car;
        const float off = dot(d, d);
        if (!closest || off < best) closest = &n, best = off;
    }
    if (!closest) return kDefaultSpeed;
    const int at = int(closest - nodes_.data()) + shift;
    return nodes_[size_t(std::clamp(at, int(closest->first), int(closest->last)))].speed;
}

// The original keeps running sums, here they are added up anew: the same but for the rounding.
float PedalControl::correction(float error, float dt) {
    const float slope = count_ && dt > 0 ? (error - samples_[0].error) / dt : 0.0f;
    std::move_backward(samples_, samples_ + kWindow - 1, samples_ + kWindow);
    samples_[0] = {error, slope, dt};
    count_ = std::min(count_ + 1, kWindow);
    float area = 0, time = 0, slopes = 0;
    for (size_t i = 0; i < count_; ++i) {
        area += samples_[i].error * samples_[i].dt;
        time += samples_[i].dt;
        slopes += samples_[i].slope;
    }
    const float integral = time > 0 ? area * float(count_) / (time * kIntegralFrames) : 0.0f;
    const float derivative = std::clamp(slopes / float(count_), -kMostSlope, kMostSlope);
    return kProportional * error + kIntegral * integral + kDerivative * derivative;
}

float PedalControl::update(float target, float speed, float dt) {
    const float error = target - speed;
    if (target < kStandStill) return pedal_ = -1.0f;
    if (target < kCrawl) return pedal_ = std::fabs(error) < kCrawlBand ? 0.0f : std::copysign(1.0f, error);
    const float rate = pedal_rate(speed);
    const float change = std::clamp(correction(error, dt), -rate, rate);
    const bool may_brake = -error >= kBrakeAbove;
    pedal_ = std::clamp(pedal_ + change, may_brake ? -1.0f : 0.0f, may_brake ? 0.0f : 1.0f);
    return pedal_;
}

OpponentPace::OpponentPace(const RoadPace& road, const RacerAiTuning& tuning, int skill, uint32_t seed)
    : road_(road),
      factor_(tuning.speed_factor(skill)),
      reach_(tuning.node_reach(skill)),
      interval_(tuning.node_interval()),
      since_(interval_),
      random_(seed) {}

float OpponentPace::target_speed(Vec3 car, float distance, float dt) {
    since_ += dt;
    if (since_ > interval_) {
        since_ = 0;
        const int most = reach_ + 1;
        shift_ = int(xorshift_next(random_) % uint32_t(2 * most)) - most;
    }
    return road_.speed(car, distance, shift_) * factor_ * scale_;
}

}  // namespace nfsu
