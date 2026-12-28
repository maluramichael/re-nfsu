// Car against a street prop. Speed.exe 1.4: 0x597980 (when a fixed prop breaks off), 0x46bae0 (impulse).
#include <algorithm>
#include <cmath>

#include "physics/prop_body.h"
#include "physics/rigid_body.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr int kSearchSteps = 6;  // halvings of the step for the moment of the first touch

// Mean of what the edges of the prop and the corners of the car have in common. Both hulls in the axes of the car.
Vec3 touch_point(const ConvexHull& car, const ConvexHull& prop, const std::vector<std::pair<Vec3, Vec3>>& lines,
                 Vec3 dir) {
    Vec3 sum;
    int count = 0;
    for (const auto& [from, to] : lines)
        for (const Vec3& p : clip_to_hull({from, to}, car)) sum = sum + p, ++count;
    for (const Vec3& p : car.points)
        if (prop.contains(p, 0)) sum = sum + p, ++count;
    return count ? sum * (1.0f / static_cast<float>(count)) : contact_point(car, prop, dir);
}

// Impulse on the car, zero while the two move apart. The prop counts with prop_term and prop_inv, 0 for a post.
struct PropImpulse {
    Vec3 n, closing;  // closing: velocity of the car at the point against the prop
    float car_term = 0, car_inv = 0;
    rigid::ContactMaterial material;

    Vec3 with(float prop_term, float prop_inv) const {
        if (dot(closing, n) >= 0) return {};
        return rigid::contact_impulse(n, closing, {car_term + prop_term, std::max(car_inv, prop_inv)}, material);
    }
};

// For the sparks: contact with the speed along the surface and the surface of the prop.
BodyContact prop_contact(const PropImpulse& before, BodyContact contact, uint32_t surface) {
    const Vec3 along = before.closing - before.n * dot(before.closing, before.n);
    contact.sliding = std::sqrt(dot(along, along));
    contact.prop_surface = surface;
    return contact;
}

rigid::ContactMaterial against_car(rigid::ContactMaterial prop) {
    return {std::max(prop.restitution, rigid::kCarMaterial.restitution),
            std::max(prop.friction, rigid::kCarMaterial.friction)};
}

float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

}  // namespace

struct PropTouch {
    Vec3 n;                // from the prop to the car
    Vec3 r_car, r_prop;    // the point from both centres of mass
    Vec3 motion;           // of the prop against the car in this step
    bool came_in = false;  // apart at the start of the step
    float free = 0;        // part of the step to go back until they are apart
    float depth = 0;       // without came_in: how far to move the prop out
};

// The prop is taken back along the relative motion of the step to the moment it touched, so that the normal is the one
// of the side that was hit. The original searches the time of impact before it moves the bodies (0x467700).
bool Vehicle::touches(const PropBody& prop, float dt, PropTouch& out) const {
    const Vec3 apart = prop.position() - body_.pos;
    const float reach = hull_->radius + prop.hull().radius;
    if (dot(apart, apart) > reach * reach) return false;

    const Vec3 axes[3] = {to_body(prop.axis(0)), to_body(prop.axis(1)), to_body(prop.axis(2))};
    out.motion = (prop.velocity() - body_.vel) * dt;
    auto hull_at = [&](float back) { return prop.hull().placed(axes, to_body(apart - out.motion * back)); };
    HullPush push, unused;
    ConvexHull other = hull_at(0);
    if (!hull_overlap(*hull_, other, {}, push)) return false;

    float touching = 0;
    out.free = 1;
    out.came_in = !hull_overlap(*hull_, hull_at(1), {}, unused);
    for (int i = 0; out.came_in && i < kSearchSteps; ++i) {
        const float middle = (touching + out.free) * 0.5f;
        const ConvexHull tried = hull_at(middle);
        if (HullPush p; hull_overlap(*hull_, tried, {}, p))
            touching = middle, push = p, other = tried;
        else
            out.free = middle;
    }
    out.depth = push.depth;
    to_world(push.dir, out.n);

    const Vec3 between = apart - out.motion * touching;
    std::vector<std::pair<Vec3, Vec3>> lines = prop.edge_lines();
    auto place = [&, offset = to_body(between)](Vec3 v) {
        return axes[0] * v.x + axes[1] * v.y + axes[2] * v.z + offset;
    };
    for (auto& [from, to] : lines) from = place(from), to = place(to);
    to_world(touch_point(*hull_, other, lines, push.dir), out.r_car);
    out.r_prop = out.r_car - between;
    return true;
}

// The car against a prop that holds: pushed out to the side as from a wall.
float Vehicle::hold_at(const PropBody& prop, const PropTouch& touch) {
    const Vec3 axes[3] = {to_body(prop.axis(0)), to_body(prop.axis(1)), to_body(prop.axis(2))};
    HullPush flat;
    if (!hull_overlap(*hull_, prop.hull().placed(axes, to_body(prop.position() - body_.pos)), to_body({0, 0, 1}), flat))
        return 0;
    Vec3 side;
    to_world(flat.dir, side);
    return resolve_contact(side, flat.depth, &touch.r_car, prop.surface());
}

bool Vehicle::collide(PropBody& prop, float dt, PropContact* contact_out) {
    if (contact_out) *contact_out = {};
    PropTouch touch;
    if (!touches(prop, dt, touch)) return false;
    auto contact = [&] {
        const Vec3 v = body_.vel + cross(body_.omega, touch.r_car) - prop.velocity_at(touch.r_prop);
        return PropImpulse{touch.n, v, collision_term(touch.r_car, touch.n), collision_inv_mass(),
                           against_car(prop.material())};
    };

    const PropImpulse before = contact();
    const Vec3 faster =
        dot(body_.vel, body_.vel) >= dot(prop.velocity(), prop.velocity()) ? body_.vel : prop.velocity();
    const Vec3 point = body_.pos + touch.r_car;
    float hit = 0, first = 0;
    if (prop.fixed()) {
        const Vec3 impulse = before.with(0, 0);
        const float value = std::max(length(impulse), length(cross(touch.r_prop, impulse)));
        if (value < prop.release_limit()) {
            if (value > 0) hit = hold_at(prop, touch);
            if (contact_out) *contact_out = {point, hit, 0};
            return true;
        }
        const Vec3 taken = impulse * (prop.release_limit() / value);
        prop.release(taken * -1.0f);
        apply_collision_impulse(touch.r_car, taken);
        hit = first = length(taken);
    }
    last_collision_time_ = double(time_);  // both bodies count a contact (0x467220)
    ++collision_contacts_;

    Vec3 impulse = contact().with(prop.impulse_term(touch.r_prop, touch.n), prop.inv_mass());
    if (dot(impulse, impulse) > 0) {
        prop.apply_impulse(touch.r_prop, impulse * -1.0f);
        // A prop against a wall lifts the car less and never presses it down (0x46c543 to 0x46c5c2).
        if (prop.at_wall()) impulse.z = std::max(impulse.z * rigid::kVerticalScale, 0.0f);
        apply_collision_impulse(touch.r_car, impulse);
        hit += length(impulse);
        if (first <= 0) first = hit;
    }
    if (hit > 0) contacts_.add(prop_contact(before, {point, faster, hit}, prop.surface()));
    // Out of the car: back to the place before the touch and on with the new motion, else straight out.
    if (touch.came_in)
        prop.set_position(prop.position() - touch.motion * touch.free +
                          (prop.velocity() - body_.vel) * (dt * touch.free));
    else
        prop.set_position(prop.position() - touch.n * touch.depth);
    refresh_state();
    if (contact_out) *contact_out = {point, hit, first * prop.inv_mass()};
    return true;
}

}  // namespace nfsu
