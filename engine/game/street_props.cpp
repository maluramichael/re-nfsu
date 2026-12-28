#include "game/street_props.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace nfsu {
namespace {

// Clean-up 0x595750, only while the pool gets full.
constexpr size_t kFewFree = 10, kNoneFree = 4;
constexpr float kFarAway = 300.0f, kFarAwayFull = 20.0f;
constexpr double kOldHit = 15.0;
constexpr float kOldHitDistance = 120.0f;

bool near_box(Vec3 p, float radius, Vec3 lo, Vec3 hi) {
    const Vec3 d = {std::max({lo.x - p.x, p.x - hi.x, 0.0f}), std::max({lo.y - p.y, p.y - hi.y, 0.0f}),
                    std::max({lo.z - p.z, p.z - hi.z, 0.0f})};
    return dot(d, d) < radius * radius;
}

}  // namespace

StreetProps::StreetProps(StreetPropData data, const TrackCollision& collision, StreetPropsMode mode)
    : data_(std::move(data)), collision_(collision), mode_(mode), props_(data_.places.size()) {
    for (size_t i = 0; i < props_.size(); ++i) props_[i].type = data_.find_class(data_.places[i].class_key);
}

bool StreetProps::wake(size_t i) {
    Prop& prop = props_[i];
    if (prop.body) return true;
    if (bodies_ >= kMaxBodies) return false;
    prop.body =
        std::make_unique<PropBody>(*prop.type, data_.find_shape(prop.type->key), data_.places[i].world, collision_);
    prop.body->set_drag(data_.places[i].has_drag());
    ++bodies_;
    return true;
}

void StreetProps::put_back(Prop& prop) {
    prop.body.reset();
    prop.untouched = 0;
    --bodies_;
}

void StreetProps::remove(Prop& prop) {
    put_back(prop);
    prop.gone = true;
}

std::vector<PropHit> StreetProps::collide(Vehicle& car, float dt) {
    std::vector<PropHit> hits;
    if (mode_ == StreetPropsMode::Off) return hits;
    const Vec3 centre = car.position();
    const float car_speed = car.speed();
    const float reach =
        car.info().hull ? car.info().hull->radius : std::sqrt(dot(car.info().dimensions, car.info().dimensions)) * 0.5f;
    for (size_t i = 0; i < props_.size(); ++i) {
        Prop& prop = props_[i];
        if (!prop.type || prop.gone) continue;
        if (!prop.body || prop.body->state() == PropState::Standing) {
            const StreetPropPlace& at = data_.places[i];
            if (!near_box(centre, reach, at.box_min, at.box_max) || !wake(i)) continue;
            prop.untouched = 0;
        }
        const bool stood = prop.body->state() == PropState::Standing;
        PropContact contact;
        if (!car.collide(*prop.body, dt, &contact)) continue;
        if (contact.impulse > 0)
            hits.push_back({0, i, prop.type->smack_type, contact.point, contact.first_speed, car_speed});
        if (stood && prop.body->state() != PropState::Standing) ++knocked_over_;
    }
    return hits;
}

bool StreetProps::may_go(const Prop& prop, const std::vector<Vec3>& viewers) const {
    const size_t free = kMaxBodies - bodies_;
    if (free >= kFewFree || prop.type->keep || prop.body->state() != PropState::Resting) return false;
    float nearest = 1e9f;
    for (const Vec3& v : viewers) {
        const Vec3 d = prop.body->position() - v;
        nearest = std::min(nearest, std::sqrt(dot(d, d)));
    }
    return nearest > (free < kNoneFree ? kFarAwayFull : kFarAway) ||
           (prop.body->seconds_since_release() > kOldHit && nearest > kOldHitDistance);
}

void StreetProps::collide_with_others(size_t i, float dt) {
    PropBody& body = *props_[i].body;
    for (size_t k = 0; k < props_.size(); ++k) {
        Prop& other = props_[k];
        if (k == i || !other.type || other.gone) continue;
        const bool loose = other.body && other.body->state() == PropState::Loose;
        if (loose && k < i) continue;  // had its turn
        const bool stands = !other.body || other.body->state() == PropState::Standing;
        const StreetPropPlace& at = data_.places[k];
        if (stands) {
            if (!near_box(body.position(), body.hull().radius, at.box_min, at.box_max) || !wake(k)) continue;
            other.untouched = 0;
        }
        if (body.collide(*other.body, dt) && stands && other.body->state() != PropState::Standing) ++knocked_over_;
    }
}

void StreetProps::collide_props(float dt) {
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].body && props_[i].body->state() == PropState::Loose) collide_with_others(i, dt);
}

void StreetProps::step(float dt, const std::vector<Vec3>& viewers) {
    for (const Prop& prop : props_)
        if (prop.body) prop.body->step(dt, collision_);
    collide_props(dt);
    for (Prop& prop : props_) {
        if (!prop.body) continue;
        const PropBody& body = *prop.body;
        prop.untouched += double(dt);
        if (body.state() == PropState::Standing) {
            if (prop.untouched >= kReturnTime) put_back(prop);
        } else if (mode_ == StreetPropsMode::ComeBack) {
            if (body.lost() || body.seconds_at_rest() >= kReturnTime) put_back(prop);
        } else if (body.lost() || (prop.type->life > 0 && body.seconds_since_release() > double(prop.type->life)) ||
                   may_go(prop, viewers)) {
            remove(prop);
        }
    }
}

std::vector<Box3> StreetProps::obstacles() const {
    std::vector<Box3> out;
    if (mode_ == StreetPropsMode::Off) return out;
    for (size_t i = 0; i < props_.size(); ++i)
        if (props_[i].type && !props_[i].gone) out.push_back({data_.places[i].box_min, data_.places[i].box_max});
    return out;
}

std::vector<StreetPropPose> StreetProps::poses() const {
    std::vector<StreetPropPose> out;
    for (size_t i = 0; i < props_.size(); ++i) {
        const Prop& prop = props_[i];
        const StreetPropPlace& at = data_.places[i];
        const bool moved = prop.body && prop.body->state() != PropState::Standing;
        StreetPropPose pose;
        pose.section = at.section;
        pose.placement = at.placement;
        pose.visible = prop.type && !prop.gone;
        if (pose.visible && !moved) continue;
        if (moved) pose.world = prop.body->world_matrix();
        out.push_back(pose);
    }
    return out;
}

}  // namespace nfsu
