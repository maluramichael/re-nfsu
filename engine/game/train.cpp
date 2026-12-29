#include "game/train.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "core/file.h"

namespace nfsu {
namespace {

constexpr double kMeetFrame = 52;                         // 0x6b5c14: the player is to be there with this frame
constexpr float kLeadMiddle = 1.2f, kLeadOutside = 1.8f;  // s, 0x6b7bb8 and 0x6b7bbc
constexpr float kLeadPerLane = 0.25f;                     // of the difference, 0x6cc90c
constexpr float kNoLead = -1;                             // beside every lane (0x42846c)
constexpr float kLastMetres = 50;                         // 0x6b7bc0
constexpr float kSteady = 0.001f;                         // m/s², below it the speed counts as constant (0x6cc8bc)
constexpr double kNever = 99999;                          // s, a car that stands (0x6cc798)
// A part stands across the road at an angle. As one box along the route it would close far more road than it covers.
constexpr size_t kPieces = 5;
constexpr float kOffRoute = 60;  // m, further away a part is no obstacle (own value)

Vec3 row(const Mat4& m, int i) {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

// The shapes lie along y.
Vec3 size_of(const CollisionShape& shape) {
    Vec3 lo = shape.points.at(0), hi = lo;
    for (const Vec3& p : shape.points) {
        lo = {(std::min)(lo.x, p.x), (std::min)(lo.y, p.y), (std::min)(lo.z, p.z)};
        hi = {(std::max)(hi.x, p.x), (std::max)(hi.y, p.y), (std::max)(hi.z, p.z)};
    }
    return {hi.y - lo.y, hi.x - lo.x, hi.z - lo.z};
}

// 0x4570d0: seconds until the car has driven so far. Negative behind the place.
double time_to(float metres, const Vehicle& car) {
    const float speed = car.speed(), acceleration = car.forward_acceleration();
    if (std::fabs(acceleration) > kSteady) {
        const float square = speed * speed + 2 * acceleration * metres;
        return double((std::sqrt((std::max)(square, 0.0f)) - speed) / acceleration);
    }
    return speed > kSteady ? double(metres / speed) : kNever;
}

}  // namespace

Train::Train(TrainData data, const ChunkFile& trackb, const Route& route) {
    std::vector<ConvexHull> hulls;
    std::vector<Vec3> sizes;
    for (const TrainPart& part : data.parts) {
        hulls.push_back(ConvexHull::from_mesh(part.shape.points, part.shape.neighbours));
        sizes.push_back(size_of(part.shape));
        parts_.push_back({part.model, data.place(part.first_frame), {}});
    }
    const float crossing = route.project(row(data.place(kMeetFrame), 3)).distance;
    track_ = std::make_shared<const Track>(
        Track{std::move(data), std::move(hulls), std::move(sizes), DragLanes(trackb, route), route, crossing});
}

double Train::duration() const {
    return double(track_->data.way.frames - 1) / track_->data.frames_per_second;
}

double Train::frame_after(size_t part, double seconds) const {
    const TrainData& data = track_->data;
    return (std::min)(data.parts[part].first_frame + (std::max)(seconds, 0.0) * data.frames_per_second,
                      double(data.way.frames - 1));
}

float Train::lead(const RouteSample& car) const {
    const int lane = track_->lanes.number(car.distance, car.lateral, track_->route.reverse());
    return lane < 0 ? kNoLead : kLeadMiddle + (kLeadOutside - kLeadMiddle) * kLeadPerLane * float(lane);
}

void Train::watch(const Vehicle& car) {
    if (started_) return;
    const uint32_t direction = track_->route.reverse() ? 2 : 1;
    const bool near = std::any_of(track_->data.triggers.begin(), track_->data.triggers.end(), [&](const auto& t) {
        const Vec3 way = car.position() - t.centre;
        return (t.directions & direction) != 0 && dot(way, way) < t.radius * t.radius;
    });
    if (!near) return;
    const RouteSample here = track_->route.project(car.position());
    const float metres = track_->route.wrap_distance(track_->crossing, here.distance);
    const double time = time_to(metres, car);
    if (time < 0) return;
    const float before = lead(here);
    wait_ = float(time) - before;
    started_ = time <= double(before) || metres < kLastMetres;
}

void Train::step(double dt) {
    if (wait_) wait_ = (std::max)(*wait_ - float(dt), 0.0f);
    if (!started_) return;
    elapsed_ = (std::min)(elapsed_ + dt, duration());
    place_parts(dt);
}

void Train::place_parts(double dt) {
    for (size_t i = 0; i < parts_.size(); ++i) {
        const Vec3 before = row(parts_[i].frame, 3);
        parts_[i].frame = track_->data.place(frame_after(i, elapsed_));
        parts_[i].velocity = (row(parts_[i].frame, 3) - before) * float(1 / dt);
    }
}

float Train::collide(Vehicle& car) const {
    float most = 0;
    for (size_t i = 0; i < parts_.size(); ++i)
        most = (std::max)(most, car.collide_with_train(track_->hulls[i], parts_[i].frame, parts_[i].velocity));
    return most;
}

void Train::forecast(std::vector<ObstacleForecast>& out) const {
    if (!started_ && !wait_) return;
    const double start = started_ ? -elapsed_ : double(*wait_);  // s from now
    for (size_t i = 0; i < parts_.size(); ++i) forecast_part(i, start, out);
}

void Train::forecast_part(size_t part, double start, std::vector<ObstacleForecast>& out) const {
    std::array<ObstacleForecast, kPieces> pieces;
    const Vec3 size{track_->sizes[part].x / float(kPieces), track_->sizes[part].y, track_->sizes[part].z};
    bool near = false;
    for (size_t k = 0; k < size_t(ObstacleForecast::kCount); ++k) {
        const double seconds = double(ObstacleForecast::kEvery) * double(k) - start;
        const Mat4 frame = track_->data.place(frame_after(part, seconds));
        for (size_t p = 0; p < kPieces; ++p) {
            const float along = size.x * (float(p) - float(kPieces - 1) / 2);
            const Vec3 middle = row(frame, 3) + row(frame, 1) * along;
            const RouteSample s = track_->route.project(middle);
            near = near || s.off_route < kOffRoute;
            pieces[p].train = true;
            pieces[p].at[k] = on_route(s, {middle, row(frame, 1), {}, size});
        }
    }
    if (near) out.insert(out.end(), pieces.begin(), pieces.end());
}

std::optional<Train> load_train_of_track(const std::string& data_dir, const ChunkFile& trackb, const Route& route) {
    if (!has_train(trackb)) return std::nullopt;
    const ChunkFile ingameb = ChunkFile::load(path_join(path_join(data_dir, "Global"), "InGameB.lzc"));
    return Train(load_train(trackb, ingameb), trackb, route);
}

}  // namespace nfsu
