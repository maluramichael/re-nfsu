#include "physics/prop_body.h"

#include <algorithm>
#include <cmath>

#include "physics/dynamics_tables.h"

namespace nfsu {
namespace {

using namespace rigid;

constexpr float kSubstep = 0.01f;                         // 0x6ef28c
constexpr float kNoShapeHalfSize = 1.5f;                  // box of a class without a collision shape
constexpr float kLiftGap = 0.05f, kLiftFall = 0.2f;       // 0x6ef290: m/s
constexpr float kSlowSpeed = 2.0f, kSlowDamping = 0.95f;  // 0x597ea0
constexpr float kStillSpeed = 0.8f, kStillDelay = 0.1f;
constexpr float kSamePoint = 0.02f;  // own: points this close to the deepest one touch as well
constexpr float kWallGap = 0.05f;    // own: distance to a wall after the contact
constexpr float kLostDepth = 5.0f;   // own: this far below the last ground it is out of the world

float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

Vec3 row(const Mat4& m, int r) {
    return {m.m[r][0], m.m[r][1], m.m[r][2]};
}

Vec3 scaled(Vec3 v, Vec3 s) {
    return {v.x * s.x, v.y * s.y, v.z * s.z};
}

}  // namespace

PropBody::PropBody(const StreetPropClass& type, const CollisionShape* shape, const Mat4& world,
                   const GroundSource& ground)
    : mass_(type.mass),
      inv_mass_(1 / type.mass),
      material_{type.restitution, type.friction},
      release_limit_(type.release_limit),
      surface_(type.surface) {
    for (int k = 0; k < 3; ++k) axis_[k] = row(world, k);
    scale_ = {length(axis_[0]), length(axis_[1]), length(axis_[2])};
    axis_[0] = normalize(axis_[0]);
    axis_[1] = normalize(axis_[1]);
    const Vec3 up = cross(axis_[0], axis_[1]);
    if (dot(up, axis_[2]) < 0) scale_.z = -scale_.z;  // mirrored
    axis_[2] = up;

    const Vec3 centre = scaled(type.centre_of_mass, scale_);
    origin_ = centre * -1.0f;
    position_ = row(world, 3) + to_world(centre);

    if (shape && !shape->points.empty()) {
        std::vector<Vec3> points;
        points.reserve(shape->points.size());
        for (const Vec3& p : shape->points) points.push_back(scaled(p, scale_) - centre);
        hull_ = ConvexHull::from_mesh(points, shape->neighbours);
        for (size_t i = 0; i < points.size() && i < shape->neighbours.size(); ++i)
            for (const uint16_t j : shape->neighbours[i])
                if (j > i && j < points.size()) edge_lines_.emplace_back(points[i], points[j]);
    }
    if (hull_.faces.empty()) {
        const float s = kNoShapeHalfSize;
        hull_ = ConvexHull::box({-s, -s, -s}, {s, s, s});
        edge_lines_.clear();
    }

    float inertia[3][3];
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 3; ++k) inertia[r][k] = type.inertia[r][k];
    inertia[2][2] *= type.yaw_inertia;
    invert3(inertia, inv_inertia_);

    raise_out_of(ground);
}

// 0x595bf0: a prop that stands in the road surface is raised and drawn lower by the same amount.
void PropBody::raise_out_of(const GroundSource& ground) {
    GroundHit hit;
    if (!ground.query(position_, hit)) return;
    float lowest = 1e9f;
    for (const Vec3& p : hull_.points) lowest = std::min(lowest, (position_ + to_world(p)).z);
    lift_ = std::max(hit.height - lowest + kLiftGap, 0.0f);
    if (lift_ > kNoShapeHalfSize) lift_ = 0;  // own: a road above the prop, not under it
    position_.z += lift_;
}

Vec3 PropBody::spin_from(Vec3 angular_momentum) const {
    const float local[3] = {dot(angular_momentum, axis_[0]), dot(angular_momentum, axis_[1]),
                            dot(angular_momentum, axis_[2])};
    Vec3 out;
    for (int r = 0; r < 3; ++r)
        out = out + axis_[r] *
                        (inv_inertia_[r][0] * local[0] + inv_inertia_[r][1] * local[1] + inv_inertia_[r][2] * local[2]);
    return out;
}

// RigidBody::UpdateDerivedState 0x585810.
void PropBody::refresh() {
    velocity_ = momentum_ * inv_mass_;
    const float v = length(velocity_);
    if (v > kMaxSpeed) {
        momentum_ = momentum_ * (kMaxSpeed / v);
        velocity_ = momentum_ * inv_mass_;
    }
    omega_ = spin_from(angular_momentum_);
    const float w = length(omega_);
    if (w > kMaxSpin) omega_ = omega_ * (kMaxSpin / w);
}

float PropBody::impulse_term(Vec3 r, Vec3 n) const {
    return inv_mass_ + dot(n, cross(spin_from(cross(r, n)), r));
}

// 0x584f60
void PropBody::apply_impulse(Vec3 r, Vec3 impulse) {
    const float size = length(impulse);
    if (size > kImpulseClamp) impulse = impulse * (kImpulseClamp / size);
    Vec3 turn = cross(r, impulse);
    const float turn_size = length(turn);
    if (turn_size > kAngularImpulseClamp) turn = turn * (kAngularImpulseClamp / turn_size);
    momentum_ = momentum_ + impulse;
    angular_momentum_ = angular_momentum_ + turn;
    refresh();
    state_ = PropState::Loose;
    release_limit_ = 0;
    since_hit_ = 0;
    at_rest_ = 0;
}

void PropBody::release(Vec3 impulse) {
    apply_impulse(to_world(origin_), impulse);
}

void PropBody::step(float dt, const TrackCollision& collision) {
    since_hit_ += double(dt);
    if (state_ == PropState::Resting) at_rest_ += double(dt);
    if (state_ != PropState::Loose) return;
    lift_ = std::max(lift_ - kLiftFall * dt, 0.0f);

    // Own rule: one plane under the centre of mass for the whole step instead of all polygons around the prop.
    if (GroundHit hit; collision.query(position_, hit)) {
        ground_ = hit;
        ground_point_ = {position_.x, position_.y, hit.height};
        has_ground_ = true;
    } else if (!has_ground_) {
        lost_ = true;
        return;
    }
    if (position_.z < ground_point_.z - kLostDepth) {
        lost_ = true;
        return;
    }

    const Vec3 before = position_;
    const int count = static_cast<int>(dt / kSubstep) + 1;
    for (int i = 0; i < count && state_ == PropState::Loose; ++i) substep(dt / static_cast<float>(count));
    touch_wall(before, collision);
}

// PhysicsSystem::IntegrateStep 0x46aa40 with RigidBody::GetDerivative 0x585410.
void PropBody::substep(float h) {
    const float spin = length(omega_);
    const float metric = std::max(length(velocity_) / kRestSpeed, spin / kRestSpin);
    const float rest_rate = dyn::kRest(metric) <= rest_ ? -kRestFall : kRestRise;
    const Vec3 force = Vec3{0, 0, -kGravity * mass_} - momentum_ * (kRestDampLinear * rest_);
    const Vec3 torque = angular_momentum_ * -(dyn::kSpinDamp(spin) + kRestDampAngular * rest_);

    position_ = position_ + velocity_ * h;
    Vec3 turned[3];
    for (int k = 0; k < 3; ++k) turned[k] = axis_[k] + cross(omega_, axis_[k]) * h;
    axis_[0] = normalize(turned[0]);
    axis_[1] = normalize(cross(turned[2], axis_[0]));
    axis_[2] = cross(axis_[0], axis_[1]);
    momentum_ = momentum_ + force * h;
    angular_momentum_ = angular_momentum_ + torque * h;
    rest_ = std::max(rest_ + rest_rate * h, 0.0f);
    refresh();

    touch_ground();
    settle();
}

void PropBody::touch_ground() {
    const Vec3 n = ground_.normal;
    float deepest = 1e9f;
    for (const Vec3& p : hull_.points) deepest = std::min(deepest, dot(position_ + to_world(p) - ground_point_, n));
    on_ground_ = deepest < 0;
    if (!on_ground_) return;
    Vec3 r;
    int touching = 0;
    for (const Vec3& p : hull_.points) {
        const Vec3 arm = to_world(p);
        if (dot(position_ + arm - ground_point_, n) < deepest + kSamePoint) r = r + arm, ++touching;
    }
    r = r * (1.0f / static_cast<float>(touching));
    position_ = position_ - n * deepest;
    const Vec3 v = velocity_at(r);
    if (dot(v, n) >= 0) return;
    const Vec3 impulse = contact_impulse(n, v, {impulse_term(r, n), inv_mass_}, material_);
    momentum_ = momentum_ + impulse;
    angular_momentum_ = angular_momentum_ + cross(r, impulse);
    refresh();
}

// 0x597fa0 and 0x597ea0: a slow prop on the ground loses speed, a very slow one stops (0x597b80).
void PropBody::settle() {
    if (!on_ground_) return;
    const float v = length(velocity_), w = length(omega_);
    if (v > kSlowSpeed || w > kSlowSpeed) return;
    momentum_ = momentum_ * kSlowDamping;
    angular_momentum_ = angular_momentum_ * kSlowDamping;
    if (v <= kStillSpeed && w <= kStillSpeed && since_hit_ >= double(kStillDelay)) {
        momentum_ = angular_momentum_ = Vec3{};
        state_ = PropState::Resting;
        at_rest_ = 0;
    }
    refresh();
}

// Own rule: the centre of mass bounces off walls, the original tests the whole hull.
void PropBody::touch_wall(Vec3 before, const TrackCollision& collision) {
    SegmentHit hit;
    at_wall_ = collision.sweep(before, position_, polygon_kind::Solid, hit);
    if (!at_wall_) return;
    position_ = hit.point + hit.normal * kWallGap;
    if (dot(velocity_, hit.normal) >= 0) return;
    momentum_ = momentum_ + contact_impulse(hit.normal, velocity_, {inv_mass_, inv_mass_}, material_);
    refresh();
}

Mat4 PropBody::world_matrix() const {
    Mat4 m = Mat4::identity();
    const Vec3 place = position_ + to_world(origin_) - Vec3{0, 0, lift_};
    const Vec3 rows[4] = {axis_[0] * scale_.x, axis_[1] * scale_.y, axis_[2] * scale_.z, place};
    for (int r = 0; r < 4; ++r) {
        m.m[r][0] = rows[r].x;
        m.m[r][1] = rows[r].y;
        m.m[r][2] = rows[r].z;
    }
    return m;
}

}  // namespace nfsu
