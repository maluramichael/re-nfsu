// The algorithm of Gilbert, Johnson and Keerthi: the point of the difference a - b that is closest to the origin.
#include "physics/hull_gap.h"

#include <array>
#include <cmath>
#include <cstddef>

namespace nfsu {
namespace {

constexpr int kMaxRounds = 32;
constexpr float kProgress = 1e-5f;   // relative, less than this is no better point
constexpr float kTouching = 1e-10f;  // m^2

struct Corner {
    Vec3 a, b;
    std::size_t index_a = 0, index_b = 0;
    float weight = 0;
    Vec3 apart() const { return a - b; }
};

struct Simplex {
    std::array<Corner, 4> corners;
    std::size_t count = 0;

    void add(const Corner& c) { corners[count++] = c; }
    Vec3 closest() const {
        Vec3 sum;
        for (std::size_t i = 0; i < count; ++i) sum = sum + corners[i].apart() * corners[i].weight;
        return sum;
    }
    bool has(Vec3 p) const {
        for (std::size_t i = 0; i < count; ++i) {
            const Vec3 d = corners[i].apart() - p;
            if (dot(d, d) <= kTouching) return true;
        }
        return false;
    }
};

std::size_t furthest(const std::vector<Vec3>& points, Vec3 dir) {
    std::size_t best = 0;
    float reach = dot(points.front(), dir);
    for (std::size_t i = 1; i < points.size(); ++i)
        if (const float d = dot(points[i], dir); d > reach) reach = d, best = i;
    return best;
}

Corner weighted(Corner c, float weight) {
    c.weight = weight;
    return c;
}

Simplex with_weights(const Corner& p, float wp, const Corner& q, float wq) {
    Simplex s;
    s.add(weighted(p, wp));
    s.add(weighted(q, wq));
    return s;
}

Simplex alone(const Corner& p) {
    Simplex s;
    s.add(weighted(p, 1));
    return s;
}

Simplex on_line(const Corner& p, const Corner& q) {
    const Vec3 a = p.apart(), along = q.apart() - a;
    const float size = dot(along, along), t = -dot(a, along);
    if (t <= 0 || size <= 0) return alone(p);
    if (t >= size) return alone(q);
    return with_weights(p, 1 - t / size, q, t / size);
}

Simplex nearer(const Simplex& s, const Simplex& t) {
    const Vec3 a = s.closest(), b = t.closest();
    return dot(b, b) < dot(a, a) ? t : s;
}

Simplex on_triangle(const Corner& p, const Corner& q, const Corner& r) {
    const Vec3 a = p.apart(), b = q.apart(), c = r.apart();
    const Vec3 n = cross(b - a, c - a);
    const float size = dot(n, n);
    if (size > 0) {
        const float wa = dot(cross(b, c), n) / size, wb = dot(cross(c, a), n) / size, wc = 1 - wa - wb;
        if (wa >= 0 && wb >= 0 && wc >= 0) {
            Simplex s = with_weights(p, wa, q, wb);
            s.add(weighted(r, wc));
            return s;
        }
    }
    return nearer(nearer(on_line(p, q), on_line(q, r)), on_line(r, p));
}

// Empty when the origin lies inside.
Simplex on_tetrahedron(const std::array<Corner, 4>& c) {
    constexpr std::size_t kFaces[4][4] = {{0, 1, 2, 3}, {0, 1, 3, 2}, {0, 2, 3, 1}, {1, 2, 3, 0}};
    Simplex best;
    for (const auto& f : kFaces) {
        const Vec3 a = c[f[0]].apart();
        const Vec3 n = cross(c[f[1]].apart() - a, c[f[2]].apart() - a);
        const float fourth = dot(c[f[3]].apart() - a, n), origin = -dot(a, n);
        if (fourth * origin > 0) continue;  // on the side of the fourth corner
        const Simplex face = on_triangle(c[f[0]], c[f[1]], c[f[2]]);
        best = best.count ? nearer(best, face) : face;
    }
    return best;
}

Simplex reduced(const Simplex& s) {
    const std::array<Corner, 4>& c = s.corners;
    if (s.count == 2) return on_line(c[0], c[1]);
    if (s.count == 3) return on_triangle(c[0], c[1], c[2]);
    return on_tetrahedron(c);
}

HullGap gap_of(const Simplex& simplex, float distance) {
    HullGap gap;
    gap.distance = distance;
    for (std::size_t i = 0; i < simplex.count; ++i) {
        const Corner& c = simplex.corners[i];
        gap.on_a = gap.on_a + c.a * c.weight;
        gap.on_b = gap.on_b + c.b * c.weight;
        gap.corners_a.push_back(c.index_a);
        gap.corners_b.push_back(c.index_b);
    }
    return gap;
}

}  // namespace

HullGap hull_gap(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    Simplex simplex = alone({a.front(), b.front()});
    Vec3 nearest = simplex.closest();
    for (int i = 0; i < kMaxRounds; ++i) {
        const float size = dot(nearest, nearest);
        if (size <= kTouching) return gap_of(simplex, 0);
        const std::size_t from_a = furthest(a, nearest * -1.0f), from_b = furthest(b, nearest);
        const Corner next{a[from_a], b[from_b], from_a, from_b};
        if (size - dot(nearest, next.apart()) <= kProgress * size || simplex.has(next.apart())) break;
        simplex.add(next);
        const Simplex smaller = reduced(simplex);
        if (!smaller.count) return gap_of(simplex, 0);
        simplex = smaller;
        const Vec3 found = simplex.closest();
        if (dot(found, found) >= size) break;
        nearest = found;
    }
    return gap_of(simplex, std::sqrt(dot(nearest, nearest)));
}

}  // namespace nfsu
