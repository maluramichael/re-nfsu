#pragma once
// Convex bodies of the contact search. The original tests the hull of a car against a slab behind every wall polygon
// and against the hulls of other cars (GJK 0x471de0, time of impact 0x467700). Here the same bodies are tested for
// overlap after the step (separating axes), docs/module-dynamics/contacts.md "Contact search".
#include <cstdint>
#include <vector>

#include "core/math.h"

namespace nfsu {

struct HullPlane {
    Vec3 n;       // outward
    float d = 0;  // inside: dot(n, p) <= d
};

struct ConvexHull {
    std::vector<Vec3> points;
    std::vector<HullPlane> faces;
    std::vector<Vec3> normals;  // directions of the faces, parallel ones once
    std::vector<Vec3> edges;    // directions of the edges, parallel ones once
    float radius = 0;           // largest distance of a point from the origin

    static ConvexHull box(Vec3 lo, Vec3 hi);
    // A closed triangle mesh given as the neighbours of every vertex, as the car shapes of the game store it.
    static ConvexHull from_mesh(const std::vector<Vec3>& points, const std::vector<std::vector<uint16_t>>& neighbours);
    // The body of a wall polygon: the face and `thickness` behind it (0x473480, 1.0 at 0x6b7270).
    static ConvexHull slab(const Vec3* corners, int count, Vec3 normal, float thickness);

    // p_new = rotate(p) + offset; `axes` are the images of x, y and z.
    ConvexHull placed(const Vec3 (&axes)[3], Vec3 offset) const;
    bool contains(Vec3 p, float margin) const;
};

struct HullPush {
    Vec3 dir;         // length 1, square to `up`
    float depth = 0;  // moving `a` this far along dir separates the two
};

// false if a and b are apart. Otherwise the shortest move of a square to `up` over all separating axes.
bool hull_overlap(const ConvexHull& a, const ConvexHull& b, Vec3 up, HullPush& out);

// Where two overlapping hulls touch: mean of the vertices inside the other one. Edge against edge: between the two
// furthest points along dir, the way a has to move.
Vec3 contact_point(const ConvexHull& a, const ConvexHull& b, Vec3 dir);

// The part of a flat convex polygon that lies inside the hull.
std::vector<Vec3> clip_to_hull(std::vector<Vec3> polygon, const ConvexHull& hull);

}  // namespace nfsu
