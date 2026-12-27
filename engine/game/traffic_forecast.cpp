// The traffic as obstacles on the race route, now and in the next seconds, for the opponents (own interface).
#include <algorithm>
#include <cmath>

#include "game/traffic.h"

namespace nfsu {
namespace {

constexpr float kAccel = 3.0f;      // m/s², own value
constexpr float kOffRoute = 60.0f;  // m, further away a car is no obstacle

struct MovingBox {
    Vec3 position, forward, velocity, size;
};

MovingBox box_of(const Vehicle& v) {
    return {v.position(), v.forward(), v.velocity(), v.info().dimensions};
}

// The box as seen from the route.
RoadObstacle on_route(const RouteSample& s, const MovingBox& box) {
    const auto& [position, forward, velocity, size] = box;
    const Vec3 across = lateral_axis(s.tangent);
    const float along = std::fabs(forward.x * s.tangent.x + forward.y * s.tangent.y);
    const float sideways = std::fabs(forward.x * across.x + forward.y * across.y);
    const float hl = size.x * 0.5f, hw = size.y * 0.5f;
    RoadObstacle o;
    o.distance = s.distance;
    o.lateral = s.lateral;
    o.speed = velocity.x * s.tangent.x + velocity.y * s.tangent.y;
    o.lateral_speed = velocity.x * across.x + velocity.y * across.y;
    o.half_length = along * hl + sideways * hw;
    o.half_width = sideways * hl + along * hw;
    o.height = position.z;
    return o;
}

}  // namespace

float TrafficCar::speed_after(float dt) const {
    return speed < target ? (std::min)(target, speed + kAccel * dt) : (std::max)(target, speed - brake_rate * dt);
}

void Traffic::obstacles(std::vector<RoadObstacle>& out) {
    out.clear();
    for (TrafficCar& car : cars_) {
        if (car.state == TrafficState::Parked) continue;
        const Vehicle& v = *car.vehicle;
        const RouteSample s = car.cursor.update(route_, v.position());
        if (s.off_route > kOffRoute) continue;
        out.push_back(on_route(s, box_of(v)));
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
