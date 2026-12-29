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
constexpr double kRestContactAge = 0.025;            // s, 0x6b5a78
constexpr float kDrag = 0.01f, kMaxForce = 1200.0f;  // 0x6ef288, 0x6b5b44
constexpr float kLostDepth = 100.0f;  // own: ends a fall beside the track, the original has no end for it

Vec3 row(const Mat4& m, int r) {
    return {m.m[r][0], m.m[r][1], m.m[r][2]};
}

Vec3 scaled(Vec3 v, Vec3 s) {
    return {v.x * s.x, v.y * s.y, v.z * s.z};
}

Vec3 transform(const float (&m)[3][3], Vec3 v) {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}

HullLines edges_of(const std::vector<Vec3>& points, const std::vector<std::vector<uint16_t>>& neighbours) {
    HullLines lines;
    for (size_t i = 0; i < points.size() && i < neighbours.size(); ++i)
        for (const uint16_t j : neighbours[i])
            if (j > i && j < points.size()) lines.emplace_back(points[i], points[j]);
    return lines;
}

// Corners as ConvexHull::box numbers them: one bit for each axis.
HullLines edges_of_box(const std::vector<Vec3>& corners) {
    HullLines lines;
    for (size_t i = 0; i < corners.size(); ++i)
        for (const size_t bit : {size_t{1}, size_t{2}, size_t{4}})
            if (!(i & bit)) lines.emplace_back(corners[i], corners[i | bit]);
    return lines;
}

}  // namespace

PropBody::PropBody(const StreetPropClass& type, const CollisionShape* shape, const Mat4& world,
                   const GroundSource& ground)
    : mass_(type.mass),
      inv_mass_(1 / type.mass),
      material_{type.restitution, type.friction},
      release_limit_(type.release_limit),
      class_centre_(type.centre_of_mass),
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
        edge_lines_ = edges_of(points, shape->neighbours);
    }
    if (hull_.faces.empty()) {
        const float s = kNoShapeHalfSize;
        hull_ = ConvexHull::box({-s, -s, -s}, {s, s, s});
        edge_lines_ = edges_of_box(hull_.points);
    }

    float inertia[3][3];
    for (int r = 0; r < 3; ++r)
        for (int k = 0; k < 3; ++k) inertia[r][k] = type.inertia[r][k];
    inertia[2][2] *= type.yaw_inertia;
    invert3(inertia, inv_inertia_);

    raise_out_of(ground);
    start_height_ = position_.z;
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
    return to_world(transform(inv_inertia_, {dot(angular_momentum, axis_[0]), dot(angular_momentum, axis_[1]),
                                             dot(angular_momentum, axis_[2])}));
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

// Oddity of the original (0x46ba50 with the matrix of 0x5951a0): the inverse inertia stays in model axes while r and n
// are in the world. The spin that follows from the impulse is right (0x585810).
float PropBody::impulse_term(Vec3 r, Vec3 n) const {
    return inv_mass_ + dot(n, cross(transform(inv_inertia_, cross(r, n)), r));
}

// 0x584f60
void PropBody::push(Vec3 r, Vec3 impulse) {
    const float size = length(impulse);
    if (size > kImpulseClamp) impulse = impulse * (kImpulseClamp / size);
    Vec3 turn = cross(r, impulse);
    const float turn_size = length(turn);
    if (turn_size > kAngularImpulseClamp) turn = turn * (kAngularImpulseClamp / turn_size);
    momentum_ = momentum_ + impulse;
    angular_momentum_ = angular_momentum_ + turn;
    refresh();
}

void PropBody::apply_impulse(Vec3 r, Vec3 impulse) {
    push(r, impulse);
    if (state_ == PropState::Standing) since_release_ = 0;
    state_ = PropState::Loose;
    release_limit_ = 0;
    at_rest_ = 0;
    still_ = false;
}

// 0x597980. The foot holds against the hit until it breaks: the share acts at the foot against the impulse (0x597a89).
// The caller applies the same share at the point of the hit, so the two turn the prop but do not move it.
// Oddity of the original: the arm is r plus the centre of mass of the class, which stays in model axes (0x5979bd), and
// the foot is minus the same vector (0x597aa3). For a turned gate that is a point up to 3.7 m beside it.
float PropBody::hold_or_release(Vec3 r, Vec3 normal) {
    const float value = std::max(length(normal), length(cross(r + class_centre_, normal)));
    if (value < release_limit_) return 1;
    const float share = release_limit_ / value;
    apply_impulse(class_centre_ * -1.0f, normal * -share);
    return share;
}

// 0x595750: the whole prop is under a road. Where no road is below or above the centre, 0x440a40 returns the height of
// the centre itself, so a prop over a hole in the collision is not lost.
bool PropBody::out_of_world(const TrackCollision& collision) const {
    float road = 0;
    if (SurfaceHit hit; collision.surface_below(position_, hit))
        road = hit.height;
    else if (!collision.ground_height_at(position_.x, position_.y, road))
        return position_.z < start_height_ - kLostDepth;
    return position_.z + hull_.radius < road;
}

void PropBody::step(float dt, const TrackCollision& collision) {
    for (double* time : {&since_release_, &since_car_, &since_wall_, &since_touch_, &touch_age_}) *time += double(dt);
    if (state_ == PropState::Resting) at_rest_ += double(dt);
    if (state_ != PropState::Loose) return;

    lost_ = out_of_world(collision);
    if (lost_) return;

    find_ground(dt, collision);
    advance(dt);
    meet_ground();
}

void PropBody::advance(float t) {
    start_ = {position_, {axis_[0], axis_[1], axis_[2]}, velocity_};
    last_step_ = t;
    const int count = static_cast<int>(t / kSubstep) + 1;
    for (int i = 0; i < count; ++i) substep(t / static_cast<float>(count));
    lift_ = std::max(lift_ - kLiftFall * t, 0.0f);
    if (still_ && touching() && touch_age_ > kRestContactAge) {  // 0x597b80
        state_ = PropState::Resting;
        at_rest_ = 0;
    }
}

// PhysicsSystem::IntegrateStep 0x46aa40 with RigidBody::GetDerivative 0x585410.
void PropBody::substep(float h) {
    const float spin = length(omega_);
    const float metric = std::max(length(velocity_) / kRestSpeed, spin / kRestSpin);
    const float rest_rate = dyn::kRest(metric) <= rest_ ? -kRestFall : kRestRise;
    Vec3 force = Vec3{0, 0, -kGravity * mass_} - momentum_ * (kRestDampLinear * rest_);
    if (drag_) {
        const float speed = length(velocity_);
        force = force - velocity_ * std::min(kDrag * speed, kMaxForce / std::max(speed, 1.0f));
    }
    const Vec3 torque = angular_momentum_ * -(dyn::kSpinDamp(spin) + kRestDampAngular * rest_);

    position_ = position_ + velocity_ * h;
    for (Vec3& axis : axis_) axis = axis + cross(omega_, axis) * h;
    momentum_ = momentum_ + force * h;
    angular_momentum_ = angular_momentum_ + torque * h;
    rest_ = std::max(rest_ + rest_rate * h, 0.0f);
    settle();
    // 0x40bd40, only after the new spin was taken from the turned axes.
    axis_[0] = normalize(axis_[0]);
    axis_[2] = normalize(cross(axis_[0], axis_[1]));
    axis_[1] = cross(axis_[2], axis_[0]);
}

// 0x597fa0 and 0x597ea0: a slow prop that touches something loses speed, a very slow one stops. The original does it
// whenever it renews the velocity: after every substep and before and after every contact.
void PropBody::settle() {
    refresh();
    const float v = length(velocity_), w = length(omega_);
    const bool slow = v <= kSlowSpeed && w <= kSlowSpeed && (touching() || still_);
    // While its contact with a car lives, the car still counts as touching (0x5980d0).
    const bool car_gone = since_car_ >= kContactTime + double(kStillDelay);
    still_ = slow && v <= kStillSpeed && w <= kStillSpeed && car_gone;
    if (!slow) return;
    momentum_ = still_ ? Vec3{} : momentum_ * kSlowDamping;
    angular_momentum_ = still_ ? Vec3{} : angular_momentum_ * kSlowDamping;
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
