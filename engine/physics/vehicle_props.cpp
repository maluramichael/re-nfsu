// Car against a street prop. Speed.exe 1.4: 0x597980 (when a fixed prop breaks off), 0x46bae0 (impulse).
#include <algorithm>
#include <cmath>

#include "physics/body_touch.h"
#include "physics/prop_body.h"
#include "physics/rigid_body.h"
#include "physics/vehicle.h"

namespace nfsu {

using rigid::length;

namespace {

// Impulse on the car, zero while the two move apart. The prop counts with prop_term and prop_inv, 0 for a post.
struct PropImpulse {
    Vec3 n, closing;  // closing: velocity of the car at the point against the prop
    float car_term = 0, car_inv = 0;
    rigid::ContactMaterial material;

    bool apart() const { return dot(closing, n) >= 0; }
    Vec3 with(float prop_term, float prop_inv) const {
        if (apart()) return {};
        return rigid::contact_impulse(n, closing, {car_term + prop_term, std::max(car_inv, prop_inv)}, material);
    }
    // Against a post, without friction.
    Vec3 normal_part() const {
        return apart() ? Vec3{} : n * rigid::normal_impulse(n, closing, {car_term, car_inv}, material);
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

}  // namespace

// The car against a prop that holds: pushed out to the side as from a wall.
float Vehicle::hold_at(const PropBody& prop, const BodyTouch& touch) {
    const Vec3 axes[3] = {to_body(prop.axis(0)), to_body(prop.axis(1)), to_body(prop.axis(2))};
    HullPush flat;
    if (!hull_overlap(*hull_, prop.hull().placed(axes, to_body(prop.position() - body_.pos)), to_body({0, 0, 1}), flat))
        return 0;
    Vec3 side;
    to_world(flat.dir, side);
    return resolve_contact(side, flat.depth, &touch.r_a, {false, prop.surface()});
}

bool Vehicle::collide(PropBody& prop, float dt, PropContact* contact_out) {
    if (contact_out) *contact_out = {};
    BodyTouch touch;
    const HullLines corners_only;  // of the car
    const TouchBody self{*hull_, {body_.axis[0], body_.axis[1], body_.axis[2]}, body_.pos, body_.vel, corners_only};
    const TouchBody other{
        prop.hull(), {prop.axis(0), prop.axis(1), prop.axis(2)}, prop.position(), prop.velocity(), prop.edge_lines()};
    if (!find_touch(self, other, dt, touch)) return false;
    prop.note_car();
    note_end_touch(touch.r_a);
    // The velocities from before the hit also count for what is left when a prop breaks off
    // (PropBody::hold_or_release).
    const Vec3 car_velocity = body_.vel, car_spin = body_.omega, prop_velocity = prop.velocity_at(touch.r_b);
    auto contact_at = [&](Vec3 r_a) {
        const Vec3 v = car_velocity + cross(car_spin, r_a) - prop_velocity;
        return PropImpulse{touch.n, v, collision_term(r_a, touch.n), collision_inv_mass(),
                           against_car(prop.material())};
    };

    PropImpulse before = contact_at(touch.r_a);
    if (prop.fixed()) before.material = against_fixed(before.material);
    const Vec3 faster =
        dot(body_.vel, body_.vel) >= dot(prop.velocity(), prop.velocity()) ? body_.vel : prop.velocity();
    const Vec3 point = body_.pos + touch.r_a;
    Vec3 arm = touch.r_a;
    float hit = 0, first = 0;
    if (prop.fixed()) {
        const float share = prop.hold_or_release(touch.r_b, before.normal_part() * -1.0f);
        if (prop.fixed()) {
            if (!before.apart()) hit = hold_at(prop, touch);
            if (contact_out) *contact_out = {point, hit, 0};
            return true;
        }
        const Vec3 taken = before.with(0, 0) * share;
        prop.apply_impulse(touch.r_b, taken * -1.0f);
        arm = apply_fixed_impulse(touch.r_a, taken);  // 0x46c330 shortens it for the rest as well
        hit = first = length(taken);
    }
    last_collision_time_ = double(time_);  // both bodies count a contact (0x467220)
    ++collision_contacts_;

    Vec3 impulse = contact_at(arm).with(prop.impulse_term(touch.r_b, touch.n), prop.inv_mass());
    if (dot(impulse, impulse) > 0) {
        prop.apply_impulse(touch.r_b, impulse * -1.0f);
        // A prop against a wall lifts the car less and never presses it down (0x46c543 to 0x46c5c2).
        if (prop.at_wall()) impulse.z = std::max(impulse.z * rigid::kVerticalScale, 0.0f);
        apply_collision_impulse(arm, impulse);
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
