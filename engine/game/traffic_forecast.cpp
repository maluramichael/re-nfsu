// The traffic as obstacles on the race route, now and in the next seconds, for the opponents (own interface).
#include <algorithm>
#include <cmath>

#include "game/traffic.h"

namespace nfsu {
namespace {

constexpr float kAccel = 3.0f;      // m/s², own value
constexpr float kOffRoute = 60.0f;  // m, further away a car is no obstacle

MovingBox box_of(const Vehicle& v) {
    return {v.position(), v.forward(), v.velocity(), v.info().dimensions};
}

}  // namespace

float TrafficCar::speed_after(float dt) const {
    return speed < target ? (std::min)(target, speed + kAccel * dt) : (std::max)(target, speed - brake_rate * dt);
}

// 0x5ab160, 0x5ab1b0: the middle of the street plus the wider half of it.
float Traffic::side_street_end(const TrafficCar& car) const {
    const RoadSection& street = *network_.section(network_.spawn_points[size_t(car.spawn_point)].section);
    const RoadNode& middle = street.nodes[street.nodes.size() / 2];
    return section_distance(street) + (std::max)(middle.width_left, middle.width_right);
}

void Traffic::obstacles(std::vector<RoadObstacle>& out) {
    out.clear();
    for (size_t i = 0; i < cars_.size(); ++i) {
        TrafficCar& car = cars_[i];
        if (car.state == TrafficState::Parked) continue;
        const Vehicle& v = *car.vehicle;
        const RouteSample s = car.cursor.update(route_, v.position());
        if (s.off_route > kOffRoute) continue;
        out.push_back(on_route(s, box_of(v)));
        out.back().id = i;
        if (car.spawn_point >= 0) out.back().side_street_end = side_street_end(car);
    }
}

void Traffic::forecast(std::vector<ObstacleForecast>& out) const {
    out.clear();
    for (const TrafficCar& car : cars_) {
        if (car.state == TrafficState::Parked) continue;
        const Vehicle& v = *car.vehicle;
        const Vec3 size = v.info().dimensions;
        RouteCursor cursor = car.cursor;
        const RouteSample now = cursor.update(route_, v.position());
        if (now.off_route > kOffRoute) continue;
        ObstacleForecast f;
        f.at.fill(on_route(now, box_of(v)));
        if (car.state == TrafficState::Driving) {
            LanePath path = car.path;
            for (size_t k = 1; k < f.at.size(); ++k) {
                const float speed = car.speed_after(ObstacleForecast::kEvery * float(k));
                path.advance(speed * ObstacleForecast::kEvery);  // at the end of the road the car stays there
                const Vec3 p = path.position(), forward = path.direction();
                f.at[k] = on_route(cursor.update(route_, p), {p, forward, forward * speed, size});
            }
        }
        out.push_back(f);
    }
}

}  // namespace nfsu
