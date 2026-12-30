#pragma once
// A contact of a car body as Contact::ResolveImpulse 0x46bae0 hands it to 0x465830, which emits the sparks.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/math.h"

namespace nfsu {

// The part of the track collision a body touched, a polygon without flag 2: road or ceiling.
struct RoadPolygonHit {
    uint32_t polygon = 0;  // index in the collision data
    Vec3 direction;        // of the impulse, length 1
};

struct BodyContact {
    Vec3 point;             // world
    Vec3 velocity;          // of the faster of the two bodies, before the impulse
    float impulse = 0;      // |impulse|, row 5 of the surface table 0x6ef2d0
    float sliding = 0;      // speed along the surface at the point in m/s, row 6
    bool with_car = false;  // car against car (surface CAR)
    // Car against a street prop: StreetPropClass::surface. 0 without with_car: a wall.
    uint32_t prop_surface = 0;
    std::optional<RoadPolygonHit> road{};  // {}: clang wants it for BodyContact{point, ...}
};

// A car against a street prop.
struct PropContact {
    Vec3 point;             // world
    float impulse = 0;      // all of it, 0 while the two move apart
    float first_speed = 0;  // m/s the first impulse gives the prop, 0 while it holds. The sound takes this (0x531670)
};

// One impulse on a car body as CarCollisionBody::ApplyImpulse 0x46a260 hands it to the damage 0x46a370.
struct BodyHit {
    Vec3 point;         // car space
    float impulse = 0;  // after the limit for light cars
};

// The contact of a car with a wall as the original keeps it, in ticks of 1/4000 s: the impulses add up (0x465830) until
// none came for 0.3 s (0x420aa5). Own simplification: one for all walls, the original has one for each polygon.
class WallHit {
public:
    void add(float impulse, int64_t now) {
        if (now - last_ >= kGap) sum_ = 0;
        sum_ += impulse;
        last_ = now;
    }
    // 0x45f264 to 0x45f295: the last impulse is new, and all of them together are a hard hit.
    [[nodiscard]] bool hard(int64_t now) const { return sum_ > kHard && now - last_ < kNew; }

private:
    static constexpr int64_t kGap = 1200;  // 0.3 s (0x7000d8)
    static constexpr int64_t kNew = 800;   // 0.2 s (0x6b7494)
    static constexpr float kHard = 10.0f;  // t m/s (0x6b7498)

    float sum_ = 0;
    int64_t last_ = 0;
};

// Which ends of a car something touched.
struct EndTouches {
    bool front = false;
    bool rear = false;
};

// What touched one car since the last take. ponytail: four are kept per step, a car has at most two wall spheres
// and seldom more than two partners at once.
template <typename T>
struct StepList {
    std::array<T, 4> list;
    int count = 0;

    void add(const T& item) {
        if (count < static_cast<int>(list.size())) list[static_cast<std::size_t>(count++)] = item;
    }
};
using BodyContacts = StepList<BodyContact>;
using BodyHits = StepList<BodyHit>;

}  // namespace nfsu
