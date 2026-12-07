#include "physics/track_collision.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace nfsu {
namespace {

// Normalen mit |z| darunter liefern keine Höhe (Division durch z); in 1001 gibt es Bodenpolygone mit z < 0.1.
constexpr float kMinNormalZ = 1e-4f;

// Kantentest in xy wie TrackPolyBody::EdgeDistanceMax 0x4400e0: je Kante a -> b
// (p.x - a.x) * (b.y - a.y) - (b.x - a.x) * (p.y - a.y); innen, wenn kein Wert über 0 liegt.
// Kanten v0v1, v1v2, v3v0 und beim Viereck v2v3. Beim Dreieck ist v3 == v2 (Test collision_polygons_all),
// die Kante v3v0 schließt es also.
float edge_value(const Vec3& a, const Vec3& b, float x, float y) {
    return (x - a.x) * (b.y - a.y) - (b.x - a.x) * (y - a.y);
}

bool inside_xy(const CollisionPolygon& p, float x, float y) {
    if (edge_value(p.v[0], p.v[1], x, y) > 0) return false;
    if (edge_value(p.v[1], p.v[2], x, y) > 0) return false;
    if (edge_value(p.v[3], p.v[0], x, y) > 0) return false;
    if (p.vertex_count == 4 && edge_value(p.v[2], p.v[3], x, y) > 0) return false;
    return true;
}

// Punkt in der Ebene innerhalb des Polygons, wie 0x440200: Kreuzprodukt je Kante mit der Normale nicht negativ.
bool inside_3d(const CollisionPolygon& p, const Vec3& q) {
    for (int i = 0; i < p.vertex_count; ++i) {
        const Vec3& a = p.v[i];
        const Vec3& b = p.v[(i + 1) % p.vertex_count];
        if (dot(cross(b - a, q - a), p.normal) < -1e-4f) return false;
    }
    return true;
}

float length_sq(const Vec3& v) {
    return dot(v, v);
}

Vec3 closest_on_segment(const Vec3& q, const Vec3& a, const Vec3& b) {
    const Vec3 ab = b - a;
    const float len_sq = length_sq(ab);
    if (len_sq <= 0) return a;
    const float t = std::min(1.0f, std::max(0.0f, dot(q - a, ab) / len_sq));
    return a + ab * t;
}

// Nächster Punkt des Polygons zu q: Lot auf die Ebene, wenn es innen liegt, sonst der nächste Kantenpunkt.
// Bewusst ohne baryzentrische Formeln: Wände mit Flag 4 sind 1016 m hoch und wenige Meter breit, dort
// verlieren Produkte der Größenordnung 1e12 in float jede Genauigkeit.
Vec3 closest_on_polygon(const CollisionPolygon& p, const Vec3& q) {
    const Vec3 on_plane = q - p.normal * (dot(p.normal, q) - p.plane_d);
    if (inside_3d(p, on_plane)) return on_plane;
    Vec3 best = p.v[0];
    float best_sq = FLT_MAX;
    for (int i = 0; i < p.vertex_count; ++i) {
        const Vec3 c = closest_on_segment(q, p.v[i], p.v[(i + 1) % p.vertex_count]);
        const float d = length_sq(q - c);
        if (d < best_sq) best_sq = d, best = c;
    }
    return best;
}

}  // namespace

unsigned polygon_kind_of(const CollisionPolygon& p) {
    if (p.is_ground()) return polygon_kind::Ground;
    unsigned k = 0;
    if (p.flags & collision_flag::Wall) k |= polygon_kind::Wall;
    if (p.flags & collision_flag::Flag8) k |= polygon_kind::Flag8;
    return k;
}

bool TrackCollision::query(const Vec3& p, GroundHit& out) const {
    SurfaceHit hit;
    if (!surface_below(p, hit)) return false;
    out.height = hit.height;
    out.normal = hit.normal;
    out.is_wall = hit.normal.z < kSteepNormalZ;
    out.surface = hit.surface;
    return true;
}

bool TrackCollision::surface_at(float x, float y, float max_z, SurfaceHit& out) const {
    // Ein Punkt liegt in genau einer 32-m-Zelle, und jedes Polygon steht in der widx-Liste jeder Zelle, die seine
    // Fläche schneidet (Test collision_polygons_all). Darum reicht hier die eine Zelle statt QueryBox 0x441c10
    // mit Radius 8 (0x440a40 -> 0x4407b0).
    const CollisionCell* cell = data_.find_cell(x, y);
    if (!cell) return false;
    const std::vector<CollisionPolygon>& polys = data_.polygons();
    const std::vector<uint16_t>& index = data_.index();
    // 0x440a40 nimmt den ersten Treffer ohne Flag 1, der streng innen liegt (sein Cache sortiert den letzten
    // Treffer nach vorn). Hier gilt der Vertrag aus ground.h: die höchste Fläche unter max_z.
    float best = -FLT_MAX;
    bool found = false;
    for (uint32_t k = cell->first; k < cell->first + cell->count; ++k) {
        const uint16_t i = index[k];
        const CollisionPolygon& poly = polys[i];
        if (!poly.is_ground() || !poly.contains_xy(x, y) || poly.normal.z < kMinNormalZ) continue;
        if (!inside_xy(poly, x, y)) continue;
        // Höhe aus der Ebene: z = -(nx * x + ny * y - d) / nz (0x440a40).
        const float z = -((poly.normal.x * x + poly.normal.y * y) - poly.plane_d) / poly.normal.z;
        if (z >= max_z || z <= best) continue;
        best = z;
        found = true;
        out.height = z;
        out.normal = poly.normal;
        out.polygon = i;
        out.flags = poly.flags;
        out.surface = poly.surface;
    }
    return found;
}

bool TrackCollision::ground_height_at(float x, float y, float& z) const {
    SurfaceHit hit;
    if (!surface_at(x, y, 99999.1f, hit)) return false;  // 0x440ce0: z = 0x47c34f8d
    z = hit.height;
    return true;
}

bool TrackCollision::sweep(const Vec3& from, const Vec3& to, unsigned kinds, SegmentHit& out) const {
    std::vector<uint32_t> candidates;
    data_.collect(std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x), std::max(from.y, to.y),
                  candidates);
    const std::vector<CollisionPolygon>& polys = data_.polygons();
    bool found = false;
    float best_t = FLT_MAX;
    for (uint32_t i : candidates) {
        const CollisionPolygon& p = polys[i];
        if (!(polygon_kind_of(p) & kinds)) continue;
        // 0x440450: Abstände beider Enden zur Ebene; nur bei Vorzeichenwechsel gibt es einen Schnitt.
        const float da = dot(p.normal, from) - p.plane_d;
        const float db = dot(p.normal, to) - p.plane_d;
        if (da * db > 0 || da == db) continue;
        const float t = da / (da - db);
        if (t >= best_t) continue;
        const Vec3 q = from + (to - from) * t;
        if (!inside_3d(p, q)) continue;
        best_t = t;
        found = true;
        out.t = t;
        out.point = q;
        out.normal = da >= 0 ? p.normal : p.normal * -1.0f;
        out.polygon = i;
        out.flags = p.flags;
    }
    return found;
}

size_t TrackCollision::sphere_contacts(const Vec3& center, float radius, unsigned kinds,
                                       std::vector<SphereContact>& out) const {
    out.clear();
    std::vector<uint32_t> candidates;
    data_.collect(center.x - radius, center.y - radius, center.x + radius, center.y + radius, candidates);
    const std::vector<CollisionPolygon>& polys = data_.polygons();
    for (uint32_t i : candidates) {
        const CollisionPolygon& p = polys[i];
        if (!(polygon_kind_of(p) & kinds)) continue;
        const Vec3 q = closest_on_polygon(p, center);
        const float dist_sq = length_sq(center - q);
        if (dist_sq >= radius * radius) continue;
        SphereContact c;
        const float dist = std::sqrt(dist_sq);
        c.point = q;
        if (dist > 1e-5f) {
            c.normal = (center - q) * (1.0f / dist);
        } else {
            // Mitte liegt in der Fläche: Normale der Ebene.
            c.normal = p.normal;
        }
        c.depth = radius - dist;
        c.polygon = i;
        c.flags = p.flags;
        out.push_back(c);
    }
    return out.size();
}

}  // namespace nfsu
