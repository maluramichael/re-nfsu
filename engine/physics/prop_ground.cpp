// Street props against the track. Speed.exe 1.4: every body first moves by the whole frame, then the contacts are taken
// one after the other, the earliest first (0x420380): back to the moment of the touch (0x46ae60), impulse, and on for
// the rest of the frame (0x46b5e0). docs/module-street-props.md "Track".
#include <algorithm>
#include <cmath>
#include <optional>

#include "physics/hull_gap.h"
#include "physics/prop_body.h"

namespace nfsu {
namespace {

using rigid::ContactMaterial;
using rigid::length;

constexpr float kPolygonThickness = 1.0f;               // 0x6b7270
constexpr size_t kMaxPolygons = 48;                     // 0x469810
constexpr ContactMaterial kGroundMaterial{0.1f, 0.6f};  // 0x466900, 0x46a910: 0x7000d4 without the flags 2 and 8
constexpr ContactMaterial kWallMaterial{0.1f, 0.3f};    // 0x46a910: 0x6cc7b4
constexpr int kContactsPerFrame = 20;                   // 0x700e5c
constexpr int kContactsPerPolygon = 2;                  // 0x700e60
constexpr int kTimeHalvings = 8;                        // 0x46ae60
constexpr float kInside = 0.0001f;                      // 0x6b71e4: not further apart than this counts as overlapping
constexpr float kTouching = 0.005f;                     // 0x6b71e8
constexpr float kStillInside = 0.0316228f;              // the square is 0.001, 0x6cc8bc
constexpr float kSearchFrom = 1.0f;                     // own: no search for a polygon that is further below
constexpr int kPushes = 20;                             // 0x46b260
constexpr float kFirstPush = 0.005f, kPushGrowth = 0.01f, kLastGrowth = 0.1f;
constexpr float kMaxLift = 0.15f;      // 0x6b724c, upwards and downwards
constexpr float kSearchMargin = 0.2f;  // own: the prop may leave a contact faster than it came

constexpr double kBodyAfter = 0.05;  // s, 0x6b7274

PropGround ground_of(uint32_t index, const CollisionPolygon& p) {
    PropGround ground;
    ground.polygon = index;
    ground.normal = p.normal;
    ground.plane_d = p.plane_d;
    ground.corners.assign(p.v, p.v + p.vertex_count);
    for (int k = 0; k < p.vertex_count; ++k) ground.corners.push_back(p.v[k] - p.normal * kPolygonThickness);
    ground.material = p.is_ground() ? kGroundMaterial : kWallMaterial;
    return ground;
}

std::vector<size_t> picked(const std::vector<size_t>& from, const std::vector<size_t>& places) {
    std::vector<size_t> out;
    out.reserve(places.size());
    for (const size_t k : places) out.push_back(from[k]);
    return out;
}

float height_over(const PropGround& ground, Vec3 p) {
    return dot(ground.normal, p) - ground.plane_d;
}

}  // namespace

// When and where a prop touched a polygon.
struct PropBody::GroundTouch {
    float back = 0;  // s before the end of the last step
    Vec3 push;       // the way out of the polygon when no moment without overlap was found
    Vec3 point;
};

void PropBody::find_ground(float dt, const TrackCollision& collision) {
    std::vector<PropGround> before = std::move(near_);
    near_.clear();
    const float reach = hull_.radius + length(velocity_) * dt + kSearchMargin;
    std::vector<uint32_t> found;
    collision.data().collect(position_.x - reach, position_.y - reach, position_.x + reach, position_.y + reach, found);
    for (const uint32_t i : found) {
        const CollisionPolygon& p = collision.data().polygons()[i];
        if (std::fabs(dot(p.normal, position_) - p.plane_d) > reach + kPolygonThickness) continue;
        const auto known = std::find_if(before.begin(), before.end(), [i](const auto& g) { return g.polygon == i; });
        near_.push_back(known != before.end() ? std::move(*known) : ground_of(i, p));
        PropGround& ground = near_.back();
        ground.contacts = 0;
        ground.since_impulse += double(dt);
        if (ground.contact_age >= 0) ground.contact_age += double(dt);
        if (ground.since_impulse > kContactTime) ground.contact_age = -1;
        if (near_.size() == kMaxPolygons) return;
    }
}

// 0x468fe0: between the start and the end of the last step in a straight line, the axes as well.
PropBody::Pose PropBody::pose_before(float back) const {
    const float share = last_step_ > 0 ? (last_step_ - back) / last_step_ : 1.0f;
    const auto between = [share](Vec3 from, Vec3 to) { return (to - from) * share + from; };
    Pose pose{between(start_.position, position_), {}, between(start_.velocity, velocity_)};
    for (int k = 0; k < 3; ++k) pose.axis[k] = between(start_.axis[k], axis_[k]);
    return pose;
}

// 0x471de0: the search starts from the corners that were closest last time. If they are still within 3.2 cm, it takes
// the two for overlapping without a further look. So most props touch the road a little before they reach it.
HullGap PropBody::gap_to(PropGround& ground, PolygonForm form, const Pose& pose) const {
    const auto own = [&](size_t k) {
        const Vec3 p = hull_.points[k];
        return pose.axis[0] * p.x + pose.axis[1] * p.y + pose.axis[2] * p.z;
    };
    std::vector<Vec3> prop, track;  // from the centre of mass
    if (ground.form == form && !ground.corners_prop.empty()) {
        for (const size_t k : ground.corners_prop) prop.push_back(own(k));
        for (const size_t k : ground.corners_track) track.push_back(ground.corners[k] - pose.position);
        HullGap last = hull_gap(prop, track);
        if (last.distance <= kStillInside) {
            last.distance = 0;
            ground.corners_prop = picked(ground.corners_prop, last.corners_a);
            ground.corners_track = picked(ground.corners_track, last.corners_b);
            return last;
        }
        prop.clear();
        track.clear();
    }
    const size_t corners = form == PolygonForm::Body ? ground.corners.size() : ground.corners.size() / 2;
    for (size_t k = 0; k < hull_.points.size(); ++k) prop.push_back(own(k));
    for (size_t k = 0; k < corners; ++k) track.push_back(ground.corners[k] - pose.position);
    HullGap gap = hull_gap(prop, track);
    ground.form = form;
    ground.corners_prop = gap.corners_a;
    ground.corners_track = gap.corners_b;
    return gap;
}

// 0x467ca0: a polygon is the front of a body 1 m deep while the prop's centre is before the middle of it, and once a
// contact has lasted. Else it is thin, and holds from both sides.
bool PropBody::overlaps(PropGround& ground) const {
    float lowest = 1e9f, highest = -1e9f;
    for (const Vec3& p : hull_.points) {
        const float height = height_over(ground, position_ + to_world(p));
        lowest = std::min(lowest, height);
        highest = std::max(highest, height);
    }
    const bool as_body = ground.contact_age > kBodyAfter || height_over(ground, position_) > -kPolygonThickness * 0.5f;
    if (lowest > kSearchFrom || highest < -kPolygonThickness - kSearchFrom) return false;
    return gap_to(ground, as_body ? PolygonForm::Body : PolygonForm::Thin,
                  {position_, {axis_[0], axis_[1], axis_[2]}, velocity_})
               .distance <= kInside;
}

// 0x46b260: along the normal in growing steps until the two are apart.
Vec3 PropBody::way_out(PropGround& ground, const Pose& pose, HullGap& gap) const {
    float way = 0, growth = kFirstPush;
    for (int i = 0; i < kPushes; ++i) {
        way += growth;
        if (growth < kLastGrowth) growth += kPushGrowth;
        Vec3 push = ground.normal * (ground.side * way);
        push.z = std::clamp(push.z, -kMaxLift, kMaxLift);
        Pose moved = pose;
        moved.position = pose.position + push;
        gap = gap_to(ground, PolygonForm::Body, moved);
        if (gap.distance > kInside) return push;
    }
    return {};
}

// 0x46ae60
PropBody::GroundTouch PropBody::touch_of(PropGround& ground) const {
    GroundTouch touch;
    float inside = 0, apart = last_step_;
    Pose pose;
    HullGap gap;
    for (int i = 0; i < kTimeHalvings; ++i) {
        touch.back = (apart - inside) * 0.5f + inside;
        pose = pose_before(touch.back);
        gap = gap_to(ground, PolygonForm::Body, pose);
        if (gap.distance > kInside && gap.distance <= kTouching) break;
        (gap.distance <= kInside ? inside : apart) = touch.back;
    }
    const bool deep = gap.distance <= kInside;
    // 0x46b070: the side of the first contact, remembered for as long as the two are near. Own: always by the centre.
    // Without a push the original goes by the closest point of the prop. At the edge between two road polygons that can
    // lie just below the plane of the second one, which then pulls the prop through the road.
    const float middle = deep ? -kPolygonThickness * 0.5f : 0.0f;
    if (ground.side == 0) ground.side = height_over(ground, pose.position) < middle ? -1.0f : 1.0f;
    if (deep) touch.push = way_out(ground, pose, gap);
    // 0x46b8c0: the middle between the closest points
    touch.point = pose.position + touch.push + (gap.on_a + gap.on_b) * 0.5f;
    return touch;
}

// 0x46b5e0. The spin is not taken back with the rest.
void PropBody::take_contact(PropGround& ground, const GroundTouch& touch) {
    const Pose pose = pose_before(touch.back);
    position_ = pose.position + touch.push;
    for (int k = 0; k < 3; ++k) axis_[k] = pose.axis[k];
    momentum_ = pose.velocity * mass_;
    settle();

    if (!touching()) since_touch_ = touch_age_ = 0;
    if (ground.contact_age < 0) ground.contact_age = ground.since_impulse = 0;
    const bool wall = std::fabs(ground.normal.z) < rigid::kWallNormalZ;
    if (wall && !at_wall()) since_wall_ = 0;
    const Vec3 r = touch.point - position_, v = velocity_at(r), n = ground.normal * ground.side;
    if (dot(v, n) < 0) {
        const ContactMaterial material{std::max(material_.restitution, ground.material.restitution),
                                       std::max(material_.friction, ground.material.friction)};
        push(r, rigid::contact_impulse(n, v, {impulse_term(r, n), inv_mass_}, material));
        since_touch_ = ground.since_impulse = 0;
        if (wall) since_wall_ = 0;
    }
    settle();
    advance(touch.back);
}

void PropBody::meet_ground() {
    for (int i = 0; i < kContactsPerFrame && !still_ && state_ == PropState::Loose; ++i) {
        PropGround* first = nullptr;
        GroundTouch earliest;
        for (PropGround& ground : near_) {
            if (ground.contacts >= kContactsPerPolygon || !overlaps(ground)) continue;
            const GroundTouch touch = touch_of(ground);
            if (!first || touch.back > earliest.back) first = &ground, earliest = touch;
        }
        if (!first) return;
        ++first->contacts;
        take_contact(*first, earliest);
    }
}

}  // namespace nfsu
