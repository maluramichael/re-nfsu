#include "hit_sound_input.h"

#include <cmath>
#include <cstddef>

#include "physics/rigid_body.h"

namespace nfsu::app {
namespace {

constexpr float kParallel = 0.707f;  // cosine, 0x6ccc68
constexpr float kAtTheEnd = 0.8f;    // cosine, 0x6cc95c
constexpr float kHeadOn = 0.707f;    // cosine, 0x6ccc70
constexpr float kVertical = 0.707f;  // z of the impulse, 0x6ccc68
constexpr float kOnRoof = 0.1f;      // z of the car's up axis below which it lies on its roof, 0x6ccc3c
constexpr float kOnFloor = 0.707f;   // the same, above: on its floor, 0x6ccc68
constexpr float kWallSearch = 0.5f;  // m around the contact, own value: the car has moved on a little since

constexpr size_t kNone = static_cast<size_t>(-1);

// The racers, then the traffic. nullptr: not on the road.
std::vector<const Vehicle*> cars_on_road(const RaceSimulation& sim) {
    std::vector<const Vehicle*> out;
    for (size_t i = 0; i < sim.racer_count(); ++i) {
        const SimRacer& r = sim.racer(i);
        const bool gone = sim.race().racer(i).knocked_out && r.knocked_for >= RaceSimulation::kKnockoutFade;
        out.push_back(gone ? nullptr : r.vehicle.get());
    }
    const Traffic* traffic = sim.traffic();
    for (size_t i = 0; traffic && i < traffic->size(); ++i)
        out.push_back(traffic->visible(i) ? traffic->car(i).vehicle.get() : nullptr);
    return out;
}

// A contact does not name its cars, but its point lies on their bodies.
size_t nearest_car(const std::vector<const Vehicle*>& cars, Vec3 point, size_t except = kNone) {
    size_t best = kNone;
    float least = 0;
    for (size_t i = 0; i < cars.size(); ++i) {
        if (!cars[i] || i == except) continue;
        const Vec3 way = cars[i]->center_of_mass() - point;
        const float distance = dot(way, way);
        if (best != kNone && distance >= least) continue;
        best = i;
        least = distance;
    }
    return best;
}

// Direction of the impulse from the wall at the contact, friction included. Without a wall there: against the motion.
Vec3 wall_impulse(const TrackCollision& collision, const BodyContact& contact, const Vehicle& car) {
    std::vector<SphereContact> walls;
    collision.sphere_contacts(contact.point, kWallSearch, polygon_kind::Wall, walls);
    const SphereContact* nearest = nullptr;
    for (const SphereContact& w : walls)
        if (!nearest || w.depth > nearest->depth) nearest = &w;
    if (!nearest) return normalize(contact.velocity * -1.0f);
    Vec3 normal = collision.data().polygons()[nearest->polygon].normal;
    normal = normalize({normal.x, normal.y, 0});
    if (dot(normal, contact.velocity) > 0) normal = normal * -1.0f;
    return normalize(rigid::contact_impulse(normal, contact.velocity, {1, 1}, car.against_fixed(rigid::kCarMaterial)));
}

HeadedCar pose_of(const Vehicle& car) {
    return {car.center_of_mass(), car.forward()};
}

}  // namespace

audio::HitPart part_hit(const HeadedCar& a, const HeadedCar& b, Vec3 point) {
    const Vec3 flat_a = normalize({a.forward.x, a.forward.y, 0}), flat_b = normalize({b.forward.x, b.forward.y, 0});
    if (std::fabs(dot(flat_a, flat_b)) <= kParallel) return audio::HitPart::End;
    const auto at_the_end = [&](const HeadedCar& car) {
        return std::fabs(dot(car.forward, normalize(point - car.center))) > kAtTheEnd;
    };
    return at_the_end(a) && at_the_end(b) ? audio::HitPart::End : audio::HitPart::Side;
}

audio::HitPart part_on_track(Vec3 forward, Vec3 up, Vec3 impulse) {
    if (std::fabs(impulse.z) <= kVertical)
        return std::fabs(dot(forward, impulse)) > kHeadOn ? audio::HitPart::End : audio::HitPart::Side;
    if (up.z < kOnRoof) return audio::HitPart::Roof;
    return up.z > kOnFloor ? audio::HitPart::Floor : audio::HitPart::End;
}

void fill_world_hits(audio::RaceSoundInput& in, const RaceSimulation& sim, const std::vector<BodyContact>& contacts) {
    in.world_hits.clear();
    if (contacts.empty()) return;
    const std::vector<const Vehicle*> cars = cars_on_road(sim);
    for (const BodyContact& contact : contacts) {
        if (contact.prop_surface != 0) continue;  // RaceSoundInput::prop_hits
        const size_t car = nearest_car(cars, contact.point);
        const size_t other = contact.with_car ? nearest_car(cars, contact.point, car) : kNone;
        if (car == kNone || (contact.with_car && other == kNone)) continue;
        audio::WorldHitSound hit;
        hit.car = static_cast<int>(car);
        hit.position = contact.point;
        hit.impulse = contact.impulse;
        hit.sliding = contact.sliding;
        hit.by_player = car < sim.humans() || (contact.with_car && other < sim.humans());
        if (contact.with_car) {
            hit.other = static_cast<int>(other);
            hit.part = part_hit(pose_of(*cars[car]), pose_of(*cars[other]), contact.point);
        } else {
            if (contact.road) hit.road_polygon = contact.road->polygon;
            hit.direction = contact.road ? contact.road->direction : wall_impulse(sim.collision(), contact, *cars[car]);
            hit.part = part_on_track(cars[car]->forward(), cars[car]->up(), hit.direction);
        }
        in.world_hits.push_back(hit);
    }
}

}  // namespace nfsu::app
