// Street props against the track and against each other. Speed.exe 1.4: every loose body looks for the track polygons
// and the bodies its box reaches (0x469580, 0x469810), each pair gets the impulse 0x46bae0.
// docs/module-street-props.md.
#include <algorithm>
#include <cmath>
#include <limits>

#include "physics/body_touch.h"
#include "physics/prop_body.h"

namespace nfsu {
namespace {

using rigid::ContactMaterial;

constexpr float kPolygonThickness = 1.0f;               // 0x6b7270
constexpr size_t kMaxPolygons = 48;                     // 0x469810
constexpr ContactMaterial kGroundMaterial{0.1f, 0.6f};  // 0x466900, 0x46a910: 0x7000d4 without the flags 2 and 8
constexpr ContactMaterial kWallMaterial{0.1f, 0.3f};    // 0x46a910: 0x6cc7b4
constexpr float kMaxPush = 0.15f;                       // 0x6b724c
constexpr float kStillInFront = 0.2f;  // own: a flat prop on a crest is a little below the plane of the next polygon
constexpr float kSamePoint = 0.02f;    // own: points this close to the deepest one touch as well

float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

ContactMaterial larger(ContactMaterial a, ContactMaterial b) {
    return {std::max(a.restitution, b.restitution), std::max(a.friction, b.friction)};
}

// What a hull and the body of a polygon have in common: how deep it reaches behind the face and the middle there.
struct Dent {
    float depth = 0;
    Vec3 point;
};

Dent dent_of(const std::vector<Vec3>& shared, const PropGround& ground) {
    Dent dent;
    for (const Vec3& p : shared) dent.depth = std::max(dent.depth, ground.plane_d - dot(ground.normal, p));
    int count = 0;
    for (const Vec3& p : shared)
        if (ground.plane_d - dot(ground.normal, p) > dent.depth - kSamePoint) dent.point = dent.point + p, ++count;
    if (count) dent.point = dent.point * (1.0f / static_cast<float>(count));
    return dent;
}

}  // namespace

void PropBody::find_ground(float dt, const TrackCollision& collision) {
    near_.clear();
    const float reach = hull_.radius + length(velocity_) * dt;
    std::vector<uint32_t> found;
    collision.data().collect(position_.x - reach, position_.y - reach, position_.x + reach, position_.y + reach, found);
    for (const uint32_t i : found) {
        const CollisionPolygon& p = collision.data().polygons()[i];
        const float distance = dot(p.normal, position_) - p.plane_d;
        // Only from the front, as for cars (0x467390). The original keeps the side of the first contact (0x46b070).
        if (distance < -kStillInFront || distance > reach) continue;
        PropGround ground;
        ground.normal = p.normal;
        ground.plane_d = p.plane_d;
        ground.slab = ConvexHull::slab(p.v, p.vertex_count, p.normal, kPolygonThickness);
        for (int k = 0; k < p.vertex_count; ++k)
            ground.posts.emplace_back(p.v[k], p.v[k] - p.normal * kPolygonThickness);
        ground.material = p.is_ground() ? kGroundMaterial : kWallMaterial;
        near_.push_back(std::move(ground));
        if (near_.size() == kMaxPolygons) return;
    }
}

void PropBody::touch_track(float h) {
    on_ground_ = false;
    for (const PropGround& ground : near_) {
        float lowest = std::numeric_limits<float>::max();
        for (const Vec3& p : hull_.points) lowest = std::min(lowest, dot(position_ + to_world(p), ground.normal));
        if (lowest < ground.plane_d) touch_polygon(ground, h);
    }
}

void PropBody::touch_polygon(const PropGround& ground, float h) {
    std::vector<Vec3> shared;
    auto add = [&shared](Vec3 from, Vec3 to, const ConvexHull& hull) {
        for (const Vec3& p : clip_to_hull({from, to}, hull)) shared.push_back(p);
    };
    for (const auto& [from, to] : edge_lines_) add(position_ + to_world(from), position_ + to_world(to), ground.slab);
    const ConvexHull placed = hull_.placed(axis_, position_);
    for (const auto& [from, to] : ground.posts) add(from, to, placed);
    const Dent dent = dent_of(shared, ground);
    if (dent.depth <= 0) return;

    on_ground_ = true;
    if (std::fabs(ground.normal.z) < rigid::kWallNormalZ) since_wall_ = 0;
    const Vec3 r = dent.point - position_, v = velocity_at(r), n = ground.normal;
    position_ = position_ + n * std::min(dent.depth, std::max(kMaxPush, length(v) * h));
    if (dot(v, n) >= 0) return;
    // With the turned inertia, unlike impulse_term: several contacts a frame would keep a lying sign rattling for 40 s.
    const float term = inv_mass_ + dot(n, cross(spin_from(cross(r, n)), r));
    push(r, rigid::contact_impulse(n, v, {term, inv_mass_}, larger(material_, ground.material)));
}

bool PropBody::collide(PropBody& other, float dt) {
    auto body = [](const PropBody& p) {
        return TouchBody{p.hull_, {p.axis_[0], p.axis_[1], p.axis_[2]}, p.position_, p.velocity_, p.edge_lines_};
    };
    BodyTouch touch;
    if (!find_touch(body(*this), body(other), dt, touch)) return false;
    const Vec3 before = velocity_, other_before = other.velocity_;
    on_prop_ = other.on_prop_ = true;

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
