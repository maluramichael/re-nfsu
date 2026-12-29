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
constexpr float kMostSlope = 2.0f;   // 0x700524
constexpr float kBrakeAbove = 2.0f;  // m/s too fast before the brake is touched at all (0x6b74a8)
constexpr float kCrawl = 5.0f;       // m/s: below it full pedals or none (0x6b74a4)
constexpr float kCrawlBand = 1.0f;   // m/s
constexpr float kStandStill = 2.0f;  // m/s: a wanted speed below it means stop (0x6ccc00)

// Cut by the slip of the tyres (0x6b7468, 0x6b746c to 0x6b7480), per m/s, m and m/s2.
constexpr float kFreeSlip = 4.0f;  // m/s
constexpr float kSlipProportional = 0.2f;
constexpr float kSlipIntegral = 0.02f;
constexpr float kSlipDerivative = 0.005f;
constexpr float kSlipBrakeProportional = 0.02f;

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

float PedalControl::correction() const {
    const float slope = std::clamp(error_.slope(), -kMostSlope, kMostSlope);
    return kProportional * error_.error() + kIntegral * error_.integral() + kDerivative * slope;
}

float slip_for_pedals(const std::array<float, 4>& wheel_slip, float forward_speed) {
    float sum = 0;
    for (const float slip : wheel_slip)
        if (std::fabs(slip) > kFreeSlip) sum += slip;
    return forward_speed < 0 ? -sum : sum;
}

// 0x45fc90 from 0x45fe9a on: the most the pedal may be pressed, a turning wheel takes from the throttle and a locked
// one from the brake.
float PedalControl::slip_limit() const {
    const float proportional = pedal_ < 0 ? kSlipBrakeProportional : kSlipProportional;
    const float parts =
        proportional * slip_.error() + kSlipIntegral * slip_.integral() + kSlipDerivative * slip_.slope();
    return std::max(1.0f - (pedal_ < 0 ? -parts : parts), 0.0f);
}

float PedalControl::update(const PedalInput& in, float dt) {
    slip_.add(in.slip, dt);
    const float error = in.target - in.speed;
    if (in.target < kStandStill) return pedal_ = -1.0f;
    if (in.target < kCrawl) return pedal_ = std::fabs(error) < kCrawlBand ? 0.0f : std::copysign(1.0f, error);
    error_.add(error, dt);
    const float rate = pedal_rate(in.speed);
    const float change = std::clamp(correction(), -rate, rate);
    const bool may_brake = -error >= kBrakeAbove;
    pedal_ = std::clamp(pedal_ + change, may_brake ? -1.0f : 0.0f, may_brake ? 0.0f : 1.0f);
    if (in.cut_by_slip) {
        const float most = slip_limit();
        pedal_ = std::clamp(pedal_, -most, most);
    }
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
