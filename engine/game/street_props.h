#pragma once
// The street props of a race: which ones stand, fly, lie or are gone (Speed.exe 1.4: pool 0x595bf0, return 0x5977f0,
// clean-up 0x595750). docs/module-street-props.md.
#include <memory>
#include <vector>

#include "assets/street_props.h"
#include "config/street_props_mode.h"
#include "physics/prop_body.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"

namespace nfsu {

// A car pushes against a prop, for the sound.
struct PropHit {
    size_t car = 0;  // whoever calls collide numbers the cars
    size_t prop = 0;
    uint32_t smack_type = 0;  // StreetPropClass::smack_type
    Vec3 point;               // world
    float speed = 0;          // m/s the hit gives the prop, 0 while it holds
    float car_speed = 0;      // m/s of the car before the hit
};

class StreetProps {
public:
    static constexpr size_t kMaxBodies = 32;    // 0x595bf0
    static constexpr double kReturnTime = 2.0;  // 0x5977f0

    // collision has to outlive the object.
    StreetProps(StreetPropData data, const TrackCollision& collision, StreetPropsMode mode);

    // The car against all props near it. Returns what it pushed against.
    std::vector<PropHit> collide(Vehicle& car, float dt);
    // After all cars. viewers: the players, far away props make room for new ones.
    void step(float dt, const std::vector<Vec3>& viewers);

    std::vector<StreetPropPose> poses() const;
    // Boxes of all props a car can hit, for a driver who steers around them.
    std::vector<Box3> obstacles() const;
    size_t size() const { return props_.size(); }
    size_t body_count() const { return bodies_; }
    int knocked_over() const { return knocked_over_; }
    const PropBody* body(size_t i) const { return props_.at(i).body.get(); }
    const StreetPropPlace& place(size_t i) const { return data_.places.at(i); }

private:
    struct Prop {
        const StreetPropClass* type = nullptr;  // nullptr: not in the class table, never drawn (0x445b00)
        std::unique_ptr<PropBody> body;         // only while it is awake
        double untouched = 0;                   // s since a car was near it
        bool gone = false;                      // removed for the rest of the race
    };
    bool wake(size_t i);
    // Loose props against all others they reach, also sleeping ones (0x469580, called for every loose body by
    // 0x420380).
    void collide_props(float dt);
    void collide_with_others(size_t i, float dt);
    void put_back(Prop& prop);
    void remove(Prop& prop);
    bool may_go(const Prop& prop, const std::vector<Vec3>& viewers) const;

    StreetPropData data_;
    const TrackCollision& collision_;
    StreetPropsMode mode_;
    std::vector<Prop> props_;  // as data_.places
    size_t bodies_ = 0;
    int knocked_over_ = 0;
};

}  // namespace nfsu
