// Street props against each other. Speed.exe 1.4: every loose body looks for the bodies its box reaches (0x469580),
// each pair gets the impulse 0x46bae0. docs/module-street-props.md.
#include <algorithm>

#include "physics/body_touch.h"
#include "physics/prop_body.h"

namespace nfsu {
namespace {

using rigid::ContactMaterial;

ContactMaterial larger(ContactMaterial a, ContactMaterial b) {
    return {std::max(a.restitution, b.restitution), std::max(a.friction, b.friction)};
}

}  // namespace

bool PropBody::collide(PropBody& other, float dt) {
    auto body = [](const PropBody& p) {
        return TouchBody{p.hull_, {p.axis_[0], p.axis_[1], p.axis_[2]}, p.position_, p.velocity_, p.edge_lines_};
    };
    BodyTouch touch;
    if (!find_touch(body(*this), body(other), dt, touch)) return false;
    const Vec3 before = velocity_, other_before = other.velocity_;
    since_touch_ = other.since_touch_ = 0;

    const rigid::ContactMaterial material = larger(material_, other.material_);
    const Vec3 v = velocity_at(touch.r_a) - other.velocity_at(touch.r_b);  // for both parts, see hold_or_release
    const bool closing = dot(v, touch.n) < 0;
    if (closing && other.fixed()) {
        const rigid::ContactMass mass{impulse_term(touch.r_a, touch.n), inv_mass_};
        const float share =
            other.hold_or_release(touch.r_b, touch.n * -rigid::normal_impulse(touch.n, v, mass, material));
        const Vec3 taken = rigid::contact_impulse(touch.n, v, mass, material) * share;
        apply_impulse(touch.r_a, taken);
        if (!other.fixed()) other.apply_impulse(touch.r_b, taken * -1.0f);
    }
    if (closing && !other.fixed()) {
        const rigid::ContactMass mass{impulse_term(touch.r_a, touch.n) + other.impulse_term(touch.r_b, touch.n),
                                      std::max(inv_mass_, other.inv_mass_)};
        const Vec3 rest = rigid::contact_impulse(touch.n, v, mass, material);
        apply_impulse(touch.r_a, rest);
        other.apply_impulse(touch.r_b, rest * -1.0f);
    }

    // Apart again: back to the moment before the touch and on with the new motion, else straight out.
    if (touch.came_in) {
        const float left = dt * touch.free;
        position_ = position_ + (velocity_ - before) * left;
        other.position_ = other.position_ + (other.velocity_ - other_before) * left;
        return true;
    }
    const float share = other.state_ == PropState::Loose ? inv_mass_ / (inv_mass_ + other.inv_mass_) : 1.0f;
    position_ = position_ + touch.n * (touch.depth * share);
    other.position_ = other.position_ - touch.n * (touch.depth * (1.0f - share));
    return true;
}

}  // namespace nfsu
