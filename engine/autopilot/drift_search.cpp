#include "autopilot/drift_search.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <numeric>
#include <utility>

#include "autopilot/parallel.h"
#include "core/sim_math.h"
#include "game/racing_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStep = RaceSimulation::kStep;
constexpr int kPieceSteps = 12;        // 0.2 s, one piece of input and the time between two decisions
constexpr int kFollowEvery = 6;        // steps between two looks at the driving line
constexpr float kMinPlanSpeed = 6.0f;  // m/s, below it only along the line: nearly at rest all chains look equally bad
constexpr float kSpinSlip = 1.25f;     // rad, above it the car spins
constexpr float kLineRoom = 8.0f;      // m beside the line that cost nothing (with 3 m event 3 was lost, NFS-6391)
constexpr float kPending = 0.8f;       // share of the running drift that counts, it can still decay
constexpr float kTailRate = 0.37f;     // points per s, step of the multiplier and (m/s)^2 in a steady drift (measured)
constexpr float kTailSpeed = 25.0f;    // m/s, more speed than this is not worth more

// Found by a search over events 50 and 56 with the GOLF and no over-car (NFS-6482).
constexpr float kMaxSpeed = 37.351f;       // m/s, above it he lifts off while following the line
constexpr float kTailTime = 0.717f;        // s of drifting on with speed and multiplier at the end of the chain
constexpr float kMultiplierWorth = 100;    // points per step of the multiplier, it stays for the next drifts
constexpr float kProgressWorth = 6;        // points per m of route
constexpr float kSpeedWorth = 5.106f;      // points per m/s along the route at the end of the chain
constexpr int kDepth = 9;                  // pieces in a chain
constexpr int kWidth = 13;                 // chains kept after each piece
constexpr int kMostPerFirst = kWidth / 3;  // of those with the same first piece
constexpr int kMostPerLevel = kWidth / 2;  // and with the same multiplier

struct Piece {
    float steer, throttle, brake, handbrake;
};
constexpr Piece kPieces[] = {{-1, 1, 0, 0}, {-0.5f, 1, 0, 0}, {0, 1, 0, 0},     {0.5f, 1, 0, 0},
                             {1, 1, 0, 0},  {-1, 1, 0, 1},    {1, 1, 0, 1},     {-1, 0, 0, 0},
                             {0, 0, 0, 0},  {1, 0, 0, 0},     {-0.5f, 0, 1, 0}, {0.5f, 0, 1, 0}};
constexpr int kFollow = static_cast<int>(std::size(kPieces));  // one more piece: back to the line
constexpr int kPieceCount = kFollow + 1;

}  // namespace

DriftSearch::DriftSearch(const AiDriver& line, const RaceSimulation& sim)
    : route_(sim.race().route()), collision_(sim.collision()), line_(line), sim_(sim) {}

VehicleControls DriftSearch::piece(int index, const Vehicle& car, float distance) const {
    if (index == kFollow) return follow_drift_line(line_, car, distance, kMaxSpeed);
    const Piece& p = kPieces[index];
    VehicleControls c;
    c.steer = p.steer;
    c.throttle = p.throttle;
    c.brake = p.brake;
    c.handbrake = p.handbrake;
    return c;
}

DriftSearch::Node DriftSearch::start(const Vehicle& car) const {
    // From the place the race knows: tracks 1306 and 1308 cross over themselves, a global search finds the other level.
    const RouteSample& here = sim_.race().racer(0).sample;
    return {car, *sim_.drift(), probe_frame(sim_, car), RouteCursor(here, car.position()), here, 0, 0, {}};
}

void DriftSearch::extend(Node& n, int index) const {
    std::vector<SphereContact> scratch;
    int contacts = 0;
    VehicleControls c;
    for (int i = 0; i < kPieceSteps; ++i) {
        if (i % kFollowEvery == 0) c = piece(index, n.car, n.here.distance);
        n.car.step(c, kStep);
        const float hit = resolve_track_contacts(collision_, n.car, scratch, contacts);
        const RouteSample at = n.cursor.update(route_, n.car.position());
        const float moved = route_.wrap_distance(at.distance, n.here.distance);
        n.here = at;
        advance_probe_frame(n.frame, n.car, hit, moved / route_.length());
        n.points.update(n.frame);
        n.extra += std::clamp(moved, -2.0f, 2.0f) * kProgressWorth;
        if (std::fabs(n.car.slip_angle()) > kSpinSlip && n.frame.speed > 3.0f) n.extra -= 150.0f * kStep;
        if (!n.car.grounded()) n.extra -= 100.0f * kStep;
    }
    Vec3 line;
    float heading = 0;
    line_.line_pose(n.here.distance, line, heading);
    const Vec3 p = n.car.position();
    n.extra -= (std::max)(0.0f, sim::hypot(p.x - line.x, p.y - line.y) - kLineRoom) * 17.0f;
    n.value = worth(n);
    n.chain.push_back(index);
}

float DriftSearch::worth(const Node& n) const {
    // The multiplier rises when one single drift reaches the threshold: count the way there as part of the step.
    float steps = static_cast<float>(n.points.multiplier());
    if (n.points.next_threshold() > 0)
        steps += 0.8f * (std::min)(1.0f, n.points.current() / static_cast<float>(n.points.next_threshold()));
    // At the end the car should not stand across or against the track.
    const Vec3 v = n.car.velocity();
    const float along = v.x * n.here.tangent.x + v.y * n.here.tangent.y;
    const float tail_speed = std::clamp(along, 0.0f, kTailSpeed);
    return n.points.total() + kPending * n.points.current() + n.extra + steps * kMultiplierWorth +
           kTailTime * kTailRate * steps * tail_speed * tail_speed + kSpeedWorth * along;
}

std::vector<DriftSearch::Node> DriftSearch::widen(const std::vector<Node>& beam) const {
    std::vector<Node> next;
    next.reserve(beam.size() * kPieceCount);
    for (const Node& n : beam)
        for (int k = 0; k < kPieceCount; ++k) next.push_back(n);
    parallel_probes(next.size(), [&](size_t i) { extend(next[i], static_cast<int>(i % kPieceCount)); });
    std::vector<size_t> order(next.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return next[a].value > next[b].value; });
    // Places are shared out by first piece and by multiplier, else copies of one drive fill the beam and the long drift
    // that raises the multiplier is dropped before it pays.
    std::array<int, kPieceCount> per_first{};
    std::array<int, 6> per_level{};  // the multiplier is 1 to 5
    std::vector<Node> kept;
    for (const size_t i : order) {
        if (kept.size() == kWidth) break;
        int& first = per_first[static_cast<size_t>(next[i].chain.front())];
        int& level = per_level[static_cast<size_t>(next[i].points.multiplier())];
        if (first >= kMostPerFirst || level >= kMostPerLevel) continue;
        ++first, ++level;
        kept.push_back(std::move(next[i]));
    }
    return kept;
}

std::vector<int> DriftSearch::best_chain(const Vehicle& car) const {
    const Node root = start(car);
    std::vector<Node> beam = {root};
    for (int depth = 0; depth < kDepth; ++depth) beam = widen(beam);
    if (chain_.empty()) return beam.front().chain;
    // The last chain, driven to its end and lengthened with the line, competes with the search.
    Node last = root;
    for (size_t d = 0; d < kDepth; ++d) extend(last, d < chain_.size() ? chain_[d] : kFollow);
    return last.value > beam.front().value ? last.chain : beam.front().chain;
}

VehicleControls DriftSearch::drive(const Vehicle& car, float dt) {
    const float at = sim_.race().racer(0).sample.distance;
    hold_ -= dt;
    if (hold_ > 0) {
        if (++frame_ % kFollowEvery == 0) current_ = piece(now_, car, at);
        return current_;
    }
    hold_ = static_cast<float>(kPieceSteps) * kStep - 0.001f;
    frame_ = 0;
    chain_ = car.speed() < kMinPlanSpeed ? std::vector<int>{kFollow} : best_chain(car);
    now_ = chain_.front();
    chain_.erase(chain_.begin());
    return current_ = piece(now_, car, at);
}

}  // namespace nfsu::autopilot
