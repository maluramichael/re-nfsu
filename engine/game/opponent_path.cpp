#include "game/opponent_path.h"

#include <algorithm>
#include <cmath>

#include "core/xorshift.h"

namespace nfsu {
namespace {

constexpr double kFirstShortcut = 12.0;  // s after the start (0x700a9c, 0x435ca0)
constexpr float kHalf = 0.5f;            // 0x6cc7dc

constexpr float kPathSeconds = 2.0f;   // 0x7006ec
constexpr float kPathMinimum = 50.0f;  // m (0x700680)
constexpr size_t kFewestPoints = 10;   // 0x5a59ae
constexpr size_t kMostPoints = 20;     // 0x4594d0
constexpr int kMostNodes = 40;         // looked at for one path (0x5a59b8)
constexpr float kSamePoint = 1.0f;     // m (0x6b7518)
constexpr float kStepBack = 20.0f;     // m: a point this close must not lie backwards (0x6b751c)

constexpr size_t kTrail = 8;         // own: nodes kept behind the car, more than the 50 m of the Block action
constexpr float kNodeReach = 30.0f;  // m, own: a car further from every node of the path is not beside it

constexpr float kOnTheLine = 2.0f;    // m: a car this close starts on the line (0x6b74e4)
constexpr float kBackPerNode = 1.0f;  // m from node to node back to the line (0x700638)
constexpr float kCarryFade = 0.04f;   // per metre (0x6b592c)

// Room to the edge of the road beside the car (0x45c550).
constexpr float kFast = 26.8216f;          // m/s, 60 mph (0x6ccc24)
constexpr float kFaster = 1.1f * kFast;    // 0x6b74d8
constexpr float kMarginFast = 0.25f;       // m (0x6b74e0)
constexpr float kMarginFaster = 0.5f;      // m (0x6b74dc)
constexpr double kMarginAfterStart = 5.0;  // s (0x6cc954)

float flat_dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y;
}

float flat_length(Vec3 d) {
    return std::sqrt(flat_dot(d, d));
}

float toward(float from, float to, float step) {
    return from + std::clamp(to - from, -step, step);
}

// 0x459980: the same number of points at equal distances along the old line, the ends stay where they are.
std::vector<Vec3> evenly_spaced(const std::vector<Vec3>& points) {
    if (points.size() < 3) return points;
    std::vector<float> at{0.0f};
    for (size_t i = 1; i < points.size(); ++i) {
        const Vec3 way = points[i] - points[i - 1];
        at.push_back(at.back() + std::sqrt(dot(way, way)));
    }
    std::vector<Vec3> out{points.front()};
    size_t next = 1;
    for (size_t i = 1; i + 1 < points.size(); ++i) {
        const float wanted = at.back() * float(i) / float(points.size() - 1);
        while (next + 1 < points.size() && at[next] < wanted) ++next;
        const float length = at[next] - at[next - 1];
        const float share = length > 0 ? (wanted - at[next - 1]) / length : 0.0f;
        out.push_back(points[next - 1] + (points[next] - points[next - 1]) * share);
    }
    out.push_back(points.back());
    return out;
}

}  // namespace

bool BranchChooser::take(size_t index, const RoadLink& link, double race_seconds) {
    for (const std::optional<Decision>& d : known_)
        if (d && d->link == index) return d->take;
    const bool yes = decide(BranchKind(link.racer_kind), race_seconds);
    known_[oldest_] = {index, yes};
    oldest_ = (oldest_ + 1) % known_.size();
    return yes;
}

bool BranchChooser::decide(BranchKind kind, double race_seconds) {
    if (kind == BranchKind::Follow) return true;
    if (kind != BranchKind::Shortcut && kind != BranchKind::Half) return false;
    if (race_seconds <= kFirstShortcut) return false;
    return next_random(random_) < (kind == BranchKind::Half ? kHalf : shortcuts_);
}

OpponentPath::OpponentPath(const RoadNetwork& roads, const Route& route, OpponentCar car, const BranchChooser& branches)
    : roads_(roads), route_(route), side_(route.reverse() ? 1 : 0), car_(car), branches_(branches) {
    car_.line = std::clamp(car_.line, 0, kRacingLines - 1);
}

void OpponentPath::clear() {
    steps_.clear();
    trail_.clear();
    passed_.reset();
}

float OpponentPath::line_offset(const RoadPlace& place) const {
    return place.at().line_offset[size_t(side_ * kRacingLines + car_.line)];
}

float OpponentPath::edge_margin(float speed) const {
    if (race_seconds_ < kMarginAfterStart || speed <= kFast) return 0.0f;
    return speed <= kFaster ? kMarginFast : kMarginFaster;
}

float PathNode::keep_on_road(float wish, float room) const {
    return std::clamp(wish, std::min(left + room, 0.0f), std::max(right - room, 0.0f));
}

// line: m to the right of the node.
PathNode OpponentPath::edges(const RoadPlace& place, float line) const {
    const RoadNode& n = place.at();
    PathNode out;
    out.left = -(side_ == 0 ? n.width_left : n.width_right) - line;
    out.right = (side_ == 0 ? n.width_right : n.width_left) - line;
    out.line = line;
    return out;
}

float OpponentPath::clamp_to_road(const Step& step, float offset, float margin) const {
    return edges(step.place, line_offset(step.place) + step.carry).keep_on_road(offset, car_.half_width + margin);
}

std::vector<PathNode> OpponentPath::nodes(Vec3 car) const {
    std::vector<PathNode> out;
    out.reserve(steps_.size());
    float distance = 0;
    Vec3 from = car;
    for (const Step& s : steps_) {
        const Vec3 way = s.place.at().position - from;
        // The car is beside the first node, so only the part along the road counts.
        distance += out.empty() ? std::max(0.0f, flat_dot(way, s.place.at().travel(side_))) : flat_length(way);
        out.push_back(edges(s.place, line_offset(s.place) + s.carry));
        out.back().distance = distance;
        out.back().offset = s.offset;
        from = s.place.at().position;
    }
    return out;
}

void OpponentPath::set_offsets(const std::vector<float>& offsets) {
    for (size_t i = 0; i < std::min(steps_.size(), offsets.size()); ++i) {
        steps_[i].offset = offsets[i];
        place_point(steps_[i]);
    }
}

const OpponentPath::Step* OpponentPath::step_beside(Vec3 position) const {
    const Step* best = nullptr;
    float best_distance = kNodeReach;
    const auto look = [&](const Step& s) {
        const Vec3 way = position - s.place.at().position;
        const float distance = std::sqrt(dot(way, way));
        if (distance < best_distance) best = &s, best_distance = distance;
    };
    std::for_each(trail_.begin(), trail_.end(), look);
    if (passed_) look(*passed_);
    std::for_each(steps_.begin(), steps_.end(), look);
    return best;
}

RoadBeside OpponentPath::beside_line(Vec3 position) const {
    const Step* step = step_beside(position);
    const RoadPlace place = step ? step->place : closest_road_place(roads_, position, side_, car_.line);
    if (!place.section) return {};
    const RoadNode& n = place.at();
    const float line = line_offset(place) + (step ? step->carry : 0.0f);
    const PathNode road = edges(place, line);
    return {dot(position - n.position, lateral_axis(n.travel(side_))) - line, road.left, road.right, line};
}

void OpponentPath::place_point(Step& step) const {
    const RoadNode& n = step.place.at();
    const float lateral = line_offset(step.place) + step.carry + step.offset;
    step.point = n.position + lateral_axis(n.travel(side_)) * lateral;
    step.point.z += (side_ == 0 ? n.cross_slope : -n.cross_slope) * lateral;
    step.route = route_.project(step.point);
}

bool OpponentPath::on_section(const RoadSection* section) const {
    if (passed_ && passed_->place.section == section) return true;
    return std::any_of(steps_.begin(), steps_.end(), [&](const Step& s) { return s.place.section == section; });
}

// Beside the road by more than half the car, and another road is closer (0x44cf30).
bool OpponentPath::left_road(Vec3 position) const {
    if (!passed_) return false;
    const RoadNode& n = passed_->place.at();
    const float lateral = dot(position - n.position, lateral_axis(n.travel(side_)));
    const float left = side_ == 0 ? n.width_left : n.width_right, right = side_ == 0 ? n.width_right : n.width_left;
    if (std::max(-lateral - left, lateral - right) <= car_.half_width) return false;
    const RoadPlace closest = closest_road_place(roads_, position, side_, car_.line);
    return closest.section && !on_section(closest.section);
}

void OpponentPath::restart(const Motion& car) {
    clear();
    Step first;
    first.place = closest_road_place(roads_, car.position, side_, car_.line);
    if (!first.place.section) return;
    const RoadNode& n = first.place.at();
    const float off = dot(car.position - n.position, lateral_axis(n.travel(side_))) - line_offset(first.place);
    first.offset = clamp_to_road(first, std::fabs(off) < kOnTheLine ? 0.0f : off, 0.0f);
    place_point(first);
    passed_ = first;
}

// 0x4594d0: after a branch the new road may start beside or behind the last point.
bool OpponentPath::leads_on(const Step& next, Vec3 car) const {
    if (steps_.empty()) return true;
    const Vec3 last = steps_.back().point;
    const Vec3 way = next.point - last;
    const float distance = flat_length(way);
    if (distance < kSamePoint) return false;
    const Vec3 before = steps_.size() > 1 ? steps_[steps_.size() - 2].point : car;
    return distance >= kStepBack || flat_dot(way, last - before) >= 0;
}

// 0x5a58d0 and 0x45c370: the next node, after a branch the old line runs into the new one, and the car comes back to
// the line.
void OpponentPath::extend(const Motion& car) {
    if (!passed_) return;
    const float speed = flat_length(car.velocity);
    const float reach = std::max(kPathSeconds * speed, kPathMinimum);
    const auto take = [&](size_t index, const RoadLink& link) { return branches_.take(index, link, race_seconds_); };
    Step last = steps_.empty() ? *passed_ : steps_.back();
    for (int looked_at = 0; looked_at < kMostNodes && steps_.size() < kMostPoints; ++looked_at) {
        if (steps_.size() >= kFewestPoints && flat_length(last.point - car.position) > reach) return;
        const std::optional<RoadPlace> place = next_road_place(roads_, last.place, side_, take);
        if (!place) return;
        Step next;
        next.place = *place;
        const RoadNode &from = last.place.at(), &to = place->at();
        if (place->over_branch) {
            const Vec3 old = from.position + lateral_axis(from.travel(side_)) * (line_offset(last.place) + last.carry);
            next.carry = dot(old - to.position, lateral_axis(to.travel(side_))) - line_offset(*place);
        } else {
            next.carry = toward(last.carry, 0.0f, kCarryFade * flat_length(to.position - from.position));
        }
        next.offset = clamp_to_road(next, toward(last.offset, 0.0f, kBackPerNode), edge_margin(speed));
        place_point(next);
        if (leads_on(next, car.position)) steps_.push_back(next);
        last = next;
    }
}

void OpponentPath::update(const Motion& car) {
    race_seconds_ = car.race_seconds;
    if (!passed_ || left_road(car.position)) restart(car);
    extend(car);
    // 0x459710: the first point the car still drives towards.
    const bool rolls = flat_length(car.velocity) > 1.0f;
    const auto behind = [&](const Step& s) {
        const Vec3 way = rolls ? car.velocity : s.place.at().travel(side_);
        return flat_dot(s.point - car.position, way) <= 0;
    };
    while (!steps_.empty() && behind(steps_.front())) {
        if (passed_) trail_.push_back(*passed_);
        if (trail_.size() > kTrail) trail_.pop_front();
        passed_ = steps_.front();
        steps_.pop_front();
    }
    if (steps_.empty()) restart(car);
    extend(car);
}

Vec3 OpponentPath::ahead(Vec3 car, float distance) const {
    std::vector<Vec3> points;
    points.reserve(steps_.size());
    for (const Step& s : steps_) points.push_back(s.point);
    points = evenly_spaced(points);  // the driver steers on its own copy of the path
    Vec3 from = car;
    float left = distance;
    for (size_t i = 0; i < points.size(); ++i) {
        const Vec3 way = points[i] - from;
        const float length = flat_length(way);
        if (length > 0 && (length >= left || i + 1 == points.size())) return from + way * (left / length);
        left -= length;
        from = points[i];
    }
    return from;
}

Vec3 OpponentPath::line_ahead() const {
    if (steps_.empty()) return {};
    const RoadNode& n = steps_.front().place.at();
    return n.position + lateral_axis(n.travel(side_)) * line_offset(steps_.front().place);
}

Vec3 OpponentPath::road_direction() const {
    if (!passed_) return {};
    return passed_->place.at().travel(side_);
}

float OpponentPath::lateral_at(float route_distance) const {
    if (steps_.empty()) return passed_ ? passed_->route.lateral : 0.0f;
    const Step* before = passed_ ? &*passed_ : &steps_.front();
    for (const Step& s : steps_) {
        const float to = route_.wrap_distance(s.route.distance, route_distance);
        if (to < 0) {
            before = &s;
            continue;
        }
        const float from = route_.wrap_distance(route_distance, before->route.distance);
        if (from <= 0 || from + to <= 0) return s.route.lateral;
        return before->route.lateral + (s.route.lateral - before->route.lateral) * from / (from + to);
    }
    return steps_.back().route.lateral;
}

}  // namespace nfsu
