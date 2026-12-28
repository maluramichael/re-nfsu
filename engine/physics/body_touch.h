#pragma once
// Where and when two moving convex bodies touched within the last step. The original searches the time of impact before
// it moves the bodies (Speed.exe 1.4: 0x467700); here the overlap after the step is taken back along the relative
// motion, so that the normal is the one of the side that was hit.
#include <utility>
#include <vector>

#include "core/math.h"
#include "physics/convex_hull.h"

namespace nfsu {

using HullLines = std::vector<std::pair<Vec3, Vec3>>;

struct TouchBody {
    const ConvexHull& hull;  // from the centre of mass, along the axes
    Vec3 axes[3];
    Vec3 position, velocity;
    const HullLines& lines;  // edges of the hull

    Vec3 to_local(Vec3 v) const { return {dot(v, axes[0]), dot(v, axes[1]), dot(v, axes[2])}; }
    Vec3 to_world(Vec3 v) const { return axes[0] * v.x + axes[1] * v.y + axes[2] * v.z; }
};

struct BodyTouch {
    Vec3 n;                // from b to a
    Vec3 r_a, r_b;         // the point from both centres of mass
    Vec3 motion;           // of b against a in this step
    bool came_in = false;  // apart at the start of the step
    float free = 0;        // part of the step to go back until they are apart
    float depth = 0;       // without came_in: how far to move them apart
};

// The edges of b and the corners of a make the point. false if a and b are apart.
[[nodiscard]] bool find_touch(const TouchBody& a, const TouchBody& b, float dt, BodyTouch& out);

}  // namespace nfsu
