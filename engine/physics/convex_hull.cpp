#include "physics/convex_hull.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

float length(Vec3 v) {
    return std::sqrt(dot(v, v));
}

void add_direction(std::vector<Vec3>& list, Vec3 v) {
    const float len = length(v);
    if (len < 1e-5f) return;
    v = v * (1 / len);
    for (const Vec3& o : list)
        if (std::fabs(dot(o, v)) > 0.9999f) return;
    list.push_back(v);
}

void add_face(ConvexHull& h, Vec3 n, Vec3 on) {
    n = normalize(n);
    h.faces.push_back({n, dot(n, on)});
    add_direction(h.normals, n);
}

void measure(ConvexHull& h) {
    for (const Vec3& p : h.points) h.radius = std::max(h.radius, length(p));
}

void project(const std::vector<Vec3>& points, Vec3 axis, float& lo, float& hi) {
    lo = 1e30f;
    hi = -1e30f;
    for (const Vec3& p : points) {
        const float v = dot(p, axis);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
}

// The shortest move of a out of b over the axes tried so far.
struct Overlap {
    const ConvexHull& a;
    const ConvexHull& b;
    Vec3 up;
    HullPush best{{}, 1e30f};

    // false if the axis separates the two
    bool test(Vec3 axis) {
        const float len = length(axis);
        if (len < 1e-4f) return true;
        axis = axis * (1 / len);
        float alo = 0, ahi = 0, blo = 0, bhi = 0;
        project(a.points, axis, alo, ahi);
        project(b.points, axis, blo, bhi);
        const float plus = bhi - alo, minus = ahi - blo;  // move a along +axis or -axis
        if (plus <= 0 || minus <= 0) return false;
        const Vec3 flat = axis - up * dot(axis, up);
        const float horizontal = length(flat);
        if (horizontal < 0.1f) return true;  // would only lift the car
        const float depth = std::min(plus, minus) / horizontal;
        if (depth < best.depth) best = {flat * ((plus < minus ? 1.0f : -1.0f) / horizontal), depth};
        return true;
    }
};

}  // namespace

ConvexHull ConvexHull::box(Vec3 lo, Vec3 hi) {
    ConvexHull h;
    for (int i = 0; i < 8; ++i) h.points.push_back({i & 1 ? hi.x : lo.x, i & 2 ? hi.y : lo.y, i & 4 ? hi.z : lo.z});
    add_face(h, {1, 0, 0}, hi);
    add_face(h, {-1, 0, 0}, lo);
    add_face(h, {0, 1, 0}, hi);
    add_face(h, {0, -1, 0}, lo);
    add_face(h, {0, 0, 1}, hi);
    add_face(h, {0, 0, -1}, lo);
    h.edges = h.normals;
    measure(h);
    return h;
}

ConvexHull ConvexHull::from_mesh(const std::vector<Vec3>& points,
                                 const std::vector<std::vector<uint16_t>>& neighbours) {
    ConvexHull h;
    for (size_t i = 0; i < points.size() && i < neighbours.size(); ++i)
        if (!neighbours[i].empty()) h.points.push_back(points[i]);  // some vertices of the files are not used
    for (size_t i = 0; i < points.size() && i < neighbours.size(); ++i) {
        for (const uint16_t j : neighbours[i]) {
            if (j <= i || j >= neighbours.size()) continue;
            add_direction(h.edges, points[j] - points[i]);
            for (const uint16_t k : neighbours[i]) {
                if (k <= j || k >= neighbours.size() ||
                    std::find(neighbours[j].begin(), neighbours[j].end(), k) == neighbours[j].end())
                    continue;
                // three vertices joined with each other: a face if the whole hull lies on one side
                const Vec3 n = normalize(cross(points[j] - points[i], points[k] - points[i]));
                float lo = 0, hi = 0;
                project(h.points, n, lo, hi);
                const float at = dot(n, points[i]);
                if (hi - at <= 0.01f)
                    add_face(h, n, points[i]);
                else if (at - lo <= 0.01f)
                    add_face(h, n * -1.0f, points[i]);
            }
        }
    }
    measure(h);
    return h;
}

ConvexHull ConvexHull::slab(const Vec3* corners, int count, Vec3 normal, float thickness) {
    ConvexHull h;
    Vec3 mid;
    for (int i = 0; i < count; ++i) {
        h.points.push_back(corners[i]);
        h.points.push_back(corners[i] - normal * thickness);
        mid = mid + corners[i];
    }
    mid = mid * (1.0f / static_cast<float>(count));
    add_face(h, normal, corners[0]);
    add_face(h, normal * -1.0f, corners[0] - normal * thickness);
    add_direction(h.edges, normal);
    for (int i = 0; i < count; ++i) {
        const Vec3 edge = corners[(i + 1) % count] - corners[i];
        if (length(edge) < 1e-4f) continue;
        add_direction(h.edges, edge);
        Vec3 side = cross(edge, normal);
        if (dot(side, corners[i] - mid) < 0) side = side * -1.0f;
        add_face(h, side, corners[i]);
    }
    measure(h);
    return h;
}

ConvexHull ConvexHull::placed(const Vec3 (&axes)[3], Vec3 offset) const {
    auto turn = [&](Vec3 v) { return axes[0] * v.x + axes[1] * v.y + axes[2] * v.z; };
    ConvexHull h;
    h.points.reserve(points.size());
    for (const Vec3& p : points) h.points.push_back(turn(p) + offset);
    for (const HullPlane& f : faces) {
        const Vec3 n = turn(f.n);
        h.faces.push_back({n, f.d + dot(n, offset)});
    }
    for (const Vec3& n : normals) h.normals.push_back(turn(n));
    for (const Vec3& e : edges) h.edges.push_back(turn(e));
    measure(h);
    return h;
}

bool ConvexHull::contains(Vec3 p, float margin) const {
    for (const HullPlane& f : faces)
        if (dot(f.n, p) > f.d + margin) return false;
    return true;
}

bool hull_overlap(const ConvexHull& a, const ConvexHull& b, Vec3 up, HullPush& out) {
    Overlap o{a, b, up};
    // the faces of b first: a wall or the other car's side separates most pairs at once
    for (const Vec3& n : b.normals)
        if (!o.test(n)) return false;
    for (const Vec3& n : a.normals)
        if (!o.test(n)) return false;
    for (const Vec3& ea : a.edges)
        for (const Vec3& eb : b.edges)
            if (!o.test(cross(ea, eb))) return false;
    if (o.best.depth >= 1e30f) return false;
    out = o.best;
    return true;
}

Vec3 contact_point(const ConvexHull& a, const ConvexHull& b, Vec3 dir) {
    Vec3 sum;
    int count = 0;
    for (const Vec3& p : a.points)
        if (b.contains(p, 0)) sum = sum + p, ++count;
    for (const Vec3& p : b.points)
        if (a.contains(p, 0)) sum = sum + p, ++count;
    if (!count) {
        Vec3 pa = a.points.front(), pb = b.points.front();
        for (const Vec3& p : a.points)
            if (dot(p, dir) < dot(pa, dir)) pa = p;
        for (const Vec3& p : b.points)
            if (dot(p, dir) > dot(pb, dir)) pb = p;
        sum = pa + pb;
        count = 2;
    }
    return sum * (1.0f / static_cast<float>(count));
}

std::vector<Vec3> clip_to_hull(std::vector<Vec3> polygon, const ConvexHull& hull) {
    std::vector<Vec3> next;
    for (const HullPlane& f : hull.faces) {
        next.clear();
        for (size_t i = 0; i < polygon.size(); ++i) {
            const Vec3 p = polygon[i], q = polygon[(i + 1) % polygon.size()];
            const float dp = dot(f.n, p) - f.d, dq = dot(f.n, q) - f.d;
            if (dp <= 0) next.push_back(p);
            if ((dp < 0 && dq > 0) || (dp > 0 && dq < 0)) next.push_back(p + (q - p) * (dp / (dp - dq)));
        }
        polygon.swap(next);
        if (polygon.empty()) break;
    }
    return polygon;
}

}  // namespace nfsu
