#pragma once
// The body of a car against the road and against ceilings, the track polygons without flag 2 (Speed.exe 1.4: 0x420380,
// 0x46ae60, 0x46b5e0). Walls: Vehicle::wall_contact. docs/module-dynamics/contacts.md "The body on the road".
#include <cstdint>
#include <optional>

#include "assets/collision.h"
#include "core/math.h"
#include "physics/convex_hull.h"

namespace nfsu {

struct BodyPose {
    Vec3 position;  // centre of mass
    Vec3 axis[3];   // forward, left, up
    Vec3 velocity;
};

// The way of a body through a step, in a straight line (0x468fe0).
struct BodyPath {
    BodyPose start, end;
    float duration = 0;  // s

    [[nodiscard]] BodyPose before_end(float back) const;
};

// The side of a polygon that holds a body: chosen at their first touch, kept while the two stay near each other
// (0x46b070, pair +0x274). A car that tips over an edge is not pulled through the road that way.
enum class PolygonSide { Unknown, Front, Back };

struct HeldSide {
    uint32_t polygon = 0;  // index in the collision data
    PolygonSide side = PolygonSide::Unknown;
};

struct RoadTouch {
    float back = 0;  // s before the end of the path
    Vec3 push;       // the way out of the polygon when no moment without overlap was found
    Vec3 point;      // world
    Vec3 normal;     // towards the body
};

// Nothing if the hull (body axes, around the centre of mass) does not cut the polygon at the end of the path. The
// first touch sets the side.
[[nodiscard]] std::optional<RoadTouch> find_road_touch(const ConvexHull& hull, const BodyPath& path,
                                                       const CollisionPolygon& polygon, PolygonSide& side);

}  // namespace nfsu
