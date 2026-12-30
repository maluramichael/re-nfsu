// After the car has moved by the whole step, the contacts are taken one after the other, the earliest first: back to
// the moment of the touch, impulse, and on for the rest of the step.
#include "physics/road_contacts.h"

#include <algorithm>
#include <cmath>
#include <vector>

#include "physics/hull_gap.h"
#include "physics/rigid_body.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {
namespace {

constexpr int kContactsPerStep = 20;    // 0x700e5c
constexpr int kContactsPerPolygon = 2;  // 0x700e60
constexpr int kTimeHalvings = 8;        // 0x46ae60
constexpr float kInside = 0.0001f;      // 0x6b71e4: not further apart than this counts as overlapping
constexpr float kTouching = 0.005f;     // 0x6b71e8
constexpr int kPushes = 20;             // 0x46b260
constexpr float kFirstPush = 0.005f, kPushGrowth = 0.01f, kLastGrowth = 0.1f;
constexpr float kMaxLift = 0.15f;                               // 0x6b724c, upwards and downwards
constexpr rigid::ContactMaterial kRoadMaterial{0.1f, 0.6f};     // 0x466900, 0x46a910: 0x7000d4
constexpr rigid::ContactMaterial kCeilingMaterial{0.1f, 0.3f};  // 0x46a910: 0x6cc7b4, flag 8

struct NearPolygon {
    uint32_t index = 0;
    const CollisionPolygon* polygon = nullptr;
    PolygonSide side = PolygonSide::Unknown;
    int contacts = 0;
};

Vec3 turned(const BodyPose& pose, Vec3 p) {
    return pose.axis[0] * p.x + pose.axis[1] * p.y + pose.axis[2] * p.z;
}

float height_over(const CollisionPolygon& polygon, Vec3 p) {
    return dot(polygon.normal, p) - polygon.plane_d;
}

// The closest points come out relative to the centre of mass.
HullGap gap_to(const ConvexHull& hull, const BodyPose& pose, const CollisionPolygon& polygon) {
    std::vector<Vec3> body, face;
    body.reserve(hull.points.size());
    for (const Vec3& p : hull.points) body.push_back(turned(pose, p));
    for (int k = 0; k < polygon.vertex_count; ++k) face.push_back(polygon.v[k] - pose.position);
    return hull_gap(body, face);
}

// Cheap: a hull that does not reach through the plane of the polygon cannot touch it.
bool cuts_plane(const ConvexHull& hull, const BodyPose& pose, const CollisionPolygon& polygon) {
    const float centre = height_over(polygon, pose.position);
    if (std::fabs(centre) > hull.radius + kInside) return false;
    float lowest = 1e9f, highest = -1e9f;
    for (const Vec3& p : hull.points) {
        const float height = centre + dot(polygon.normal, turned(pose, p));
        lowest = std::min(lowest, height);
        highest = std::max(highest, height);
    }
    return lowest <= kInside && highest >= -kInside;
}

// 0x46b070: the side where the middle of the hull was at the start of the path (0x468ec0).
PolygonSide side_of(const ConvexHull& hull, const BodyPose& start, const CollisionPolygon& polygon) {
    Vec3 lo = hull.points[0], hi = hull.points[0];
    for (const Vec3& p : hull.points) {
        lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
        hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
    }
    const Vec3 middle = start.position + turned(start, (lo + hi) * 0.5f);
    return height_over(polygon, middle) < 0 ? PolygonSide::Back : PolygonSide::Front;
}

// 0x46b260: along the normal in growing steps until the two are apart.
Vec3 way_out(const ConvexHull& hull, const BodyPose& pose, const CollisionPolygon& polygon, Vec3 normal) {
    float way = 0, growth = kFirstPush;
    Vec3 push;
    BodyPose moved = pose;
    for (int i = 0; i < kPushes && gap_to(hull, moved, polygon).distance <= kInside; ++i) {
        way += growth;
        if (growth < kLastGrowth) growth += kPushGrowth;
        push = normal * way;
        push.z = std::clamp(push.z, -kMaxLift, kMaxLift);
        moved.position = pose.position + push;
    }
    return push;
}

std::vector<NearPolygon> near_polygons(const TrackCollision& collision, Vec3 centre, float reach,
                                       const std::vector<HeldSide>& held) {
    std::vector<uint32_t> found;
    collision.data().collect(centre.x - reach, centre.y - reach, centre.x + reach, centre.y + reach, found);
    std::vector<NearPolygon> out;
    for (const uint32_t i : found) {
        const CollisionPolygon& p = collision.data().polygons()[i];
        if (polygon_kind_of(p) == polygon_kind::Wall || std::fabs(height_over(p, centre)) > reach) continue;
        const auto known = std::find_if(held.begin(), held.end(), [i](const HeldSide& h) { return h.polygon == i; });
        out.push_back({i, &p, known == held.end() ? PolygonSide::Unknown : known->side});
    }
    return out;
}

}  // namespace

BodyPose BodyPath::before_end(float back) const {
    const float share = duration > 0 ? (duration - back) / duration : 1.0f;
    const auto between = [share](Vec3 from, Vec3 to) { return (to - from) * share + from; };
    BodyPose pose{between(start.position, end.position), {}, between(start.velocity, end.velocity)};
    for (int k = 0; k < 3; ++k) pose.axis[k] = between(start.axis[k], end.axis[k]);
    return pose;
}

std::optional<RoadTouch> find_road_touch(const ConvexHull& hull, const BodyPath& path, const CollisionPolygon& polygon,
                                         PolygonSide& side) {
    if (!cuts_plane(hull, path.end, polygon) || gap_to(hull, path.end, polygon).distance > kInside) return {};
    RoadTouch touch;
    float inside = 0, apart = path.duration;
    BodyPose pose;
    for (int i = 0; i < kTimeHalvings; ++i) {
        touch.back = (apart - inside) * 0.5f + inside;
        pose = path.before_end(touch.back);
        const float distance = gap_to(hull, pose, polygon).distance;
        if (distance > kInside && distance <= kTouching) break;
        (distance <= kInside ? inside : apart) = touch.back;
    }
    if (side == PolygonSide::Unknown) side = side_of(hull, path.start, polygon);
    touch.normal = polygon.normal * (side == PolygonSide::Back ? -1.0f : 1.0f);
    touch.push = way_out(hull, pose, polygon, touch.normal);
    pose.position = pose.position + touch.push;
    const HullGap gap = gap_to(hull, pose, polygon);
    touch.point = pose.position + (gap.on_a + gap.on_b) * 0.5f;  // 0x46b8c0
    return touch;
}

BodyPose Vehicle::pose() const {
    return {body_.pos, {body_.axis[0], body_.axis[1], body_.axis[2]}, body_.vel};
}

// 0x46b5e0. The spin is not taken back with the rest. The parts follow before and after the impulse (0x46b744,
// 0x46b75a): the second time the wheels stand still, so the springs do not take the jump for a movement.
void Vehicle::take_road_contact(BodyPath& path, const RoadTouch& touch, uint32_t polygon,
                                rigid::ContactMaterial material) {
    const BodyPose at = path.before_end(touch.back);
    body_.pos = at.position + touch.push;
    for (int k = 0; k < 3; ++k) body_.axis[k] = at.axis[k];
    rigid::make_square(body_.axis);
    body_.momentum = at.velocity * body_.mass;
    refit_parts();
    ++collision_contacts_;

    const Vec3 r = touch.point - body_.pos, closing = body_.vel + cross(body_.omega, r);
    const float approach = dot(closing, touch.normal);
    if (approach < 0) {
        const rigid::ContactMass mass{collision_term(r, touch.normal), collision_inv_mass()};
        const Vec3 impulse = rigid::contact_impulse(touch.normal, closing, mass, against_fixed(material));
        BodyContact contact;
        contact.point = touch.point;
        contact.velocity = body_.vel;
        contact.impulse = rigid::length(impulse);
        contact.sliding = rigid::length(closing - touch.normal * approach);
        contact.road = RoadPolygonHit{polygon, normalize(impulse)};
        road_contacts_.add(contact);
        road_impulse_ = std::max(road_impulse_, contact.impulse);
        apply_fixed_impulse(r, impulse);
    }
    refit_parts();
    path.start = pose();
    path.duration = touch.back;
    move(touch.back);
    path.end = pose();
}

void Vehicle::meet_road(const TrackCollision& collision) {
    road_impulse_ = 0;
    if (!info_.hull) return;  // the box in its place reaches into the road
    BodyPath path{step_start_, pose(), step_dt_};
    const float moved = rigid::length(path.end.position - path.start.position);
    std::vector<NearPolygon> near = near_polygons(collision, body_.pos, hull_->radius + moved, held_sides_);
    int taken = 0;
    for (; taken < kContactsPerStep; ++taken) {
        NearPolygon* first = nullptr;
        RoadTouch earliest;
        for (NearPolygon& n : near) {
            if (n.contacts >= kContactsPerPolygon) continue;
            const std::optional<RoadTouch> touch = find_road_touch(*hull_, path, *n.polygon, n.side);
            if (touch && (!first || touch->back > earliest.back)) first = &n, earliest = *touch;
        }
        if (!first) break;
        ++first->contacts;
        take_road_contact(path, earliest, first->index, first->polygon->is_ground() ? kRoadMaterial : kCeilingMaterial);
    }
    held_sides_.clear();
    for (const NearPolygon& n : near)
        if (n.side != PolygonSide::Unknown) held_sides_.push_back({n.index, n.side});
    if (taken > 0) refresh_state();
}

}  // namespace nfsu
