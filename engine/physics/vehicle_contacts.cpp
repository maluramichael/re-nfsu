// Contacts of a car with walls and other cars. Speed.exe 1.4, against street props: vehicle_props.cpp.
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "physics/rigid_body.h"
#include "physics/vehicle.h"

// Impulse as Contact::ResolveImpulse 0x46bae0 with the values of CarCollisionBody:
//   restitution max(0.1, 0.1) (vtable+0x6c, 0x466900 -> 0x6cc7b8), j = -(1 + e) vn / sum of the terms of both bodies
//   1/m + n·((I⁻¹(r×n))×r) (CarCollisionBody 0x46a080: 1/m at most 1/1.85 (0x6b727c), 0x46a0c0: I⁻¹ times 0.4
//   (0x6b7280); track polygon 0), at least 0.3 / largest 1/m (0x70009c). Friction max(0.3, 0.3) (0x466910 ->
//   0x6cc7b4) times j against the sliding, in proportion below 1 m/s (0x7000a8), none below 1e-5 (0x6ccb7c).
//   Against a track polygon the whole impulse counts, the factor 0x6b7268 is for a prop at a wall only
//   (vehicle_props.cpp, docs/module-dynamics.md).
namespace nfsu {

using namespace rigid;

namespace {

constexpr float kMinMass = 1.85f;        // 0x6b727c
constexpr float kInertiaScale = 0.4f;    // 0x6b7280 (1.0 after a crash, car+0x38 == 1)
constexpr float kWallThickness = 1.0f;   // 0x6b7270, depth of the body of a wall polygon
constexpr float kCrashImpulse = 30.0f;   // 0x6b72bc (0x465d00)
constexpr float kHeadOnCos = 0.9f;       // 0x6b7250
constexpr float kGlancingBounce = 0.5f;  // 0x6b7254
constexpr float kUprightZ = 0.7f;        // 0x6cca04
constexpr float kSlideFriction = 0.1f;   // set at 0x46c09b
constexpr float kBrakeSpeed = 30.0f;     // 0x6ccac0, m/s
constexpr float kBrakeImpulse = 0.4f;    // 0x6b7258
constexpr float kArmSpeed = 1.75f;       // 0x6b7260

// 0x46c620: at an upright wall the car bounces half as much, unless the contact at the arm r lies straight ahead of or
// behind the centre of mass.
ContactMaterial wall_material(Vec3 r, Vec3 forward) {
    ContactMaterial material = kCarMaterial;
    if (std::fabs(dot(normalize(r), forward)) < kHeadOnCos) material.restitution *= kGlancingBounce;
    return material;
}

}  // namespace

float Vehicle::collision_inv_mass() const {
    return std::min(body_.inv_mass, 1.0f / kMinMass);
}

float Vehicle::collision_inertia_scale() const {
    return reset_state_ == 1 ? 1.0f : kInertiaScale;  // 0x6b7280: 1.0 after an impact (car+0x38 == 1)
}

// Oddity of the original (0x46ba50 with the matrix of 0x46a0c0): the inverse inertia stays in model axes while r and n
// are in the world, so the same hit is stronger or weaker depending on which way the car points. This holds for walls,
// cars and street props alike. The spin that follows from the impulse is right (0x585810, omega_from).
float Vehicle::collision_term(Vec3 r, Vec3 n) const {
    const Vec3 turn = rigid::transform(inv_inertia(), cross(r, n)) * collision_inertia_scale();
    return collision_inv_mass() + dot(n, cross(turn, r));
}

// 0x46c00c to 0x46c09b: a car that is not tipped over slides along everything that does not give way (1/m = 0: track
// polygons and street props that still stand). The value replaces the larger friction of both bodies.
rigid::ContactMaterial Vehicle::against_fixed(rigid::ContactMaterial material) const {
    if (body_.axis[2].z > kUprightZ) material.friction = kSlideFriction;
    return material;
}

// 0x46c223 to 0x46c3d9: above 30 m/s something that does not give way also brakes an upright car with 0.4 against its
// motion (x and y only), and the arm gets the shorter the faster the car is, so a wall hardly turns it at high speed.
// The damage gets the short arm too (0x46a31e).
// 0x46c26c has a softer brake up to 16 m/s, which the limit of 30 makes unreachable.
Vec3 Vehicle::apply_fixed_impulse(Vec3 r, Vec3 impulse) {
    const float speed = length(body_.vel);
    if (body_.axis[2].z <= kUprightZ || speed <= kBrakeSpeed) {
        apply_collision_impulse(r, impulse);
        return r;
    }
    const float size = length(impulse);
    const float brake = -1.0f / speed * kBrakeImpulse;
    const Vec3 braked = impulse + Vec3{body_.vel.x * brake, body_.vel.y * brake, 0};
    const Vec3 arm = r * (size / (speed / kArmSpeed + size));
    apply_collision_impulse(arm, braked);
    return arm;
}

// CarCollisionBody::ApplyImpulse 0x46a260: impulse times min(1, (1/1.85) / (1/m)), then RigidBody 0x584f60: impulse
// limited to 1000, angular impulse r × J limited to 10 and times 0.4 (1.0 after a crash).
void Vehicle::apply_collision_impulse(Vec3 r, Vec3 impulse) {
    impulse = impulse * (collision_inv_mass() / body_.inv_mass);
    const float il = length(impulse);
    hits_.add({to_body(body_.pos + r - position()), il});
    if (il > kImpulseClamp) impulse = impulse * (kImpulseClamp / il);
    Vec3 ang = cross(r, impulse);
    const float al = length(ang);
    if (al > kAngularImpulseClamp) ang = ang * (kAngularImpulseClamp / al);
    body_.momentum = body_.momentum + impulse;
    body_.ang_momentum = body_.ang_momentum + ang * collision_inertia_scale();
    body_.vel = body_.momentum * body_.inv_mass;
    body_.omega = omega_from(body_.ang_momentum);
}

// 0x46c3f3 to 0x46c52a: a hit that crashes a car (pair+0x10, set at 0x465eb4) does not tip over a car that stands on
// all four wheels. Its arm loses the part along the up axis, the impulse itself was computed with the full arm.
Vec3 Vehicle::crash_arm(Vec3 r) const {
    if (wheels_on_ground_ != 4) return r;
    const Vec3 up = body_.axis[2];
    return r - up * dot(r, up);
}

void Vehicle::shift_horizontal(Vec3 d) {
    d.z = 0;
    body_.pos = body_.pos + d;
    for (Wheel& w : w_) {
        w.hub = w.hub + d;
        w.contact = w.contact + d;
    }
}

Vec3 Vehicle::to_body(Vec3 w) const {
    return {dot(w, body_.axis[0]), dot(w, body_.axis[1]), dot(w, body_.axis[2])};
}

bool Vehicle::wall_contact(const Vec3* corners, int count, Vec3 face_normal, WallContact& out) const {
    // A wall counts from the front only: the sphere test 0x467390 reports "apart" while the car's centre of mass is
    // behind the face, so its bodies never get to the distance test. Without this a car hits the far side of a pillar.
    if (dot(face_normal, body_.pos - corners[0]) <= 0) return false;
    std::array<Vec3, 4> local{};
    for (int i = 0; i < count; ++i) local[static_cast<size_t>(i)] = to_body(corners[i] - body_.pos);
    const Vec3 n = to_body(face_normal);
    const ConvexHull slab = ConvexHull::slab(local.data(), count, n, kWallThickness);
    HullPush push;
    if (!hull_overlap(*hull_, slab, to_body({0, 0, 1}), push)) return false;

    // Where the impulse acts: the points of the car that are furthest in the wall. A wall end or a post may stick
    // into the side of the car, then those points lie outside the wall and the part of its face inside the car counts.
    float least = 1e9f;
    for (const Vec3& p : hull_->points) least = std::min(least, dot(p, push.dir));
    Vec3 point;
    int found = 0;
    for (const Vec3& p : hull_->points)
        if (dot(p, push.dir) < least + 0.02f) point = point + p, ++found;
    point = point * (1.0f / static_cast<float>(found));
    if (!slab.contains(point - n * dot(point - local[0], n), 0.05f)) {
        const std::vector<Vec3> inside = clip_to_hull({local.begin(), local.begin() + count}, *hull_);
        if (!inside.empty()) {
            point = {};
            for (const Vec3& p : inside) point = point + p;
            point = point * (1.0f / static_cast<float>(inside.size()));
        }
    }
    out.depth = push.depth;
    out.upright = std::fabs(face_normal.z) < kWallNormalZ;
    to_world(push.dir, out.normal);
    to_world(point, out.point);
    return true;
}

// Wall, prop or train: push out horizontally, then the impulse against something that does not give way (mass 0) at the
// contact point.
// 0x44ecd0 with the axes of 0x464f20: ahead is where the car moves to, or where it points when it hardly moves. At the
// outer edges a touch counts for the side.
bool Vehicle::just_hit_wall() const {
    const bool front_down =
        std::any_of(w_.begin(), w_.end(), [](const Wheel& w) { return w.axle == 0 && w.in_contact; });
    return mover_ == Mover::Full && front_down && wall_hit_.hard(ticks());
}

void Vehicle::note_end_touch(Vec3 r) {
    constexpr float kHardlyMoves = 1.0f;  // m/s (0x6cc7bc)
    constexpr float kEndShare = 0.95f;    // of the width (0x6b75fc)
    Vec3 ahead = body_.axis[0];
    if (length(body_.vel) > kHardlyMoves) ahead = body_.vel * (dot(body_.vel, ahead) < 0 ? -1.0f : 1.0f);
    ahead = normalize({ahead.x, ahead.y, 0});
    const float aside = std::fabs(r.x * ahead.y - r.y * ahead.x);
    if (aside > kEndShare * info_.dimensions.y * 0.5f) return;
    (dot(r, ahead) > 0 ? end_touches_.front : end_touches_.rear) = true;
}

float Vehicle::resolve_contact(Vec3 normal, float depth, const Vec3* point, FixedBody other) {
    Vec3 n = {normal.x, normal.y, 0};
    const float len = length(n);
    if (len < 0.1f || depth <= 0) return 0;
    last_collision_time_ = double(time_);  // CarCollisionBody+0x14c
    ++collision_contacts_;                 // [car+0x3c]+0x1c (CollisionBodyWitness 0x467220)
    n = n * (1 / len);
    shift_horizontal(n * depth);
    Vec3 r;
    if (point) {
        r = *point;
    } else {
        const Vec3 dir = to_body(n);
        float least = 1e9f;
        for (const Vec3& p : hull_->points) least = std::min(least, dot(p, dir));
        Vec3 sum;
        int count = 0;
        for (const Vec3& p : hull_->points)
            if (dot(p, dir) < least + 0.05f) sum = sum + p, ++count;
        to_world(sum * (1.0f / static_cast<float>(count)), r);
    }
    note_end_touch(r);
    const Vec3 vp = body_.vel + cross(body_.omega, r) - other.velocity;
    const float vn = dot(vp, n);
    float j = 0;
    if (vn < 0) {
        const ContactMaterial material = other.upright_wall ? wall_material(r, body_.axis[0]) : kCarMaterial;
        const Vec3 impulse =
            contact_impulse(n, vp, {collision_term(r, n), collision_inv_mass()}, against_fixed(material));
        j = length(impulse);
        BodyContact contact;
        contact.point = body_.pos + r;
        contact.velocity = body_.vel;
        contact.impulse = j;
        contact.sliding = length(vp - n * vn);
        contact.prop_surface = other.prop_surface;
        contact.with_car = other.train;
        contacts_.add(contact);
        if (other.upright_wall) wall_hit_.add(j, ticks());
        // 0x4663d0: a train crashes a car from the same impulse on as another car, in every kind of race.
        if (other.train && j >= kCrashImpulse && reset_state_ == 0) {
            reset_state_ = 1;
            r = crash_arm(r);
        }
        apply_fixed_impulse(r, impulse);
    }
    refresh_state();
    return j;
}

float Vehicle::collide_with_train(const ConvexHull& hull, const Mat4& frame, Vec3 velocity) {
    const auto row = [&](int i) { return Vec3{frame.m[i][0], frame.m[i][1], frame.m[i][2]}; };
    const Vec3 apart = row(3) - body_.pos;
    const float reach = hull_->radius + hull.radius;
    if (dot(apart, apart) > reach * reach) return 0;
    const Vec3 axes[3] = {to_body(row(0)), to_body(row(1)), to_body(row(2))};
    const ConvexHull other = hull.placed(axes, to_body(apart));
    HullPush push;
    if (!hull_overlap(*hull_, other, to_body({0, 0, 1}), push)) return 0;
    Vec3 away, point;
    to_world(push.dir, away);
    to_world(contact_point(*hull_, other, push.dir), point);
    FixedBody train;
    train.train = true;
    train.velocity = velocity;
    return resolve_contact(away, push.depth, &point, train);
}

// Car against car: the hulls of both (hull_overlap), each moved half the way apart, contact point = mean of the
// vertices inside the other body. The impulse between two CarCollisionBody is the one above.
bool Vehicle::collide(Vehicle& a, Vehicle& b, float* impulse_out) {
    if (impulse_out) *impulse_out = 0;
    const Vec3 apart = b.body_.pos - a.body_.pos;
    const float reach = a.hull_->radius + b.hull_->radius;
    if (dot(apart, apart) > reach * reach) return false;
    // b seen from a's body axes
    const Vec3 axes[3] = {a.to_body(b.body_.axis[0]), a.to_body(b.body_.axis[1]), a.to_body(b.body_.axis[2])};
    const ConvexHull other = b.hull_->placed(axes, a.to_body(apart));
    HullPush push;
    if (!hull_overlap(*a.hull_, other, a.to_body({0, 0, 1}), push)) return false;
    Vec3 n;
    a.to_world(push.dir, n);  // from b to a
    n.z = 0;
    n = normalize(n);

    a.last_collision_time_ = double(a.time_);
    b.last_collision_time_ = double(b.time_);
    ++a.collision_contacts_;  // [car+0x3c]+0x1c
    ++b.collision_contacts_;
    Vec3 point;
    a.to_world(contact_point(*a.hull_, other, push.dir), point);
    point = point + a.body_.pos;

    a.shift_horizontal(n * (push.depth * 0.5f));
    b.shift_horizontal(n * (-push.depth * 0.5f));
    const Vec3 ra = point - a.body_.pos, rb = point - b.body_.pos;
    a.note_end_touch(ra);
    b.note_end_touch(rb);
    const Vec3 vrel = (a.body_.vel + cross(a.body_.omega, ra)) - (b.body_.vel + cross(b.body_.omega, rb));
    const float vn = dot(vrel, n);
    float hit = 0;
    if (vn < 0) {
        const float denom = a.collision_term(ra, n) + b.collision_term(rb, n);
        const float max_inv = std::max(a.collision_inv_mass(), b.collision_inv_mass());
        const Vec3 impulse = contact_impulse(n, vrel, {denom, max_inv}, kCarMaterial);
        hit = length(impulse);
        if (impulse_out) *impulse_out = hit;
        BodyContact contact;
        contact.point = point;
        contact.velocity = length(a.body_.vel) >= length(b.body_.vel) ? a.body_.vel : b.body_.vel;
        contact.impulse = hit;
        contact.sliding = length(vrel - n * vn);
        contact.with_car = true;
        a.contacts_.add(contact);
        // 0x46bae0 calls 0x465830 -> 0x465d00 (0x46c3ee) before it applies the impulse (0x46c5d2), so the crashing
        // hit already turns the cars with the factor of state 1.
        const bool crash = hit >= kCrashImpulse && (a.reset_state_ == 0 || b.reset_state_ == 0);
        if (crash) {
            if (a.reset_state_ == 0) a.reset_state_ = 1;
            if (b.reset_state_ == 0) b.reset_state_ = 1;
        }
        a.apply_collision_impulse(crash ? a.crash_arm(ra) : ra, impulse);
        b.apply_collision_impulse(crash ? b.crash_arm(rb) : rb, impulse * -1.0f);
    }
    a.refresh_state();
    b.refresh_state();
    return true;
}

}  // namespace nfsu
