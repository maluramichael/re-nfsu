#include "game/route.h"

#include <cmath>
#include <stdexcept>

namespace nfsu {
namespace {

float len_xy(Vec3 v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

// Sprungweite, ab der UpdateCursor 0x443a10 neu über alle Knoten sucht (0x6cc7c4 = 128.0).
constexpr float kCursorJump = 128.0f;

}  // namespace

Route::Route(const TrackData& data, bool reverse, size_t path_index) : reverse_(reverse) {
    if (path_index >= data.paths.size()) throw std::out_of_range("Route: Pfadindex außerhalb der Routentabelle");
    const RoutePath& path = data.paths[path_index];
    closed_ = path.closed;
    length_ = path.length;
    for (int i = path.first_node; i < path.end_node; ++i) {
        pts_.push_back({data.nodes[i].x, data.nodes[i].y, 0.0f});
        dist_.push_back(data.nodes[i].distance);
    }
    // Ein Rundkurs, dessen letzter Knoten wieder auf dem ersten liegt, braucht kein Schlussstück der Länge 0.
    if (closed_ && pts_.size() > 2 && len_xy(pts_.back() - pts_.front()) < 0.01f) {
        pts_.pop_back();
        dist_.pop_back();
    }
    if (pts_.size() < 2) throw std::runtime_error("Route: weniger als zwei Knoten");

    // Streckenmaß aus den Knoten (+0x10), wenn es plausibel ist (beginnt bei 0, steigt, bleibt unter der Länge).
    // Sonst Polylinie auf die Routenlänge (+0xc) skaliert. ponytail: Rückfall für Dateien ohne Streckenmaß.
    bool usable = std::fabs(dist_[0]) < 1.0f;
    for (size_t i = 1; i < dist_.size() && usable; ++i) usable = dist_[i] > dist_[i - 1] && dist_[i] <= length_ + 1.0f;
    if (!usable) {
        float total = 0;
        std::vector<float> acc(pts_.size(), 0.0f);
        for (size_t i = 1; i < pts_.size(); ++i) acc[i] = total += len_xy(pts_[i] - pts_[i - 1]);
        if (closed_) total += len_xy(pts_.front() - pts_.back());
        for (size_t i = 0; i < pts_.size(); ++i) dist_[i] = acc[i] * (length_ / total);
    }

    const size_t n = pts_.size();
    const size_t count = closed_ ? n : n - 1;
    for (size_t i = 0; i < count; ++i) {
        Segment s;
        s.a = i;
        s.b = (i + 1) % n;
        const Vec3 d = pts_[s.b] - pts_[s.a];
        s.len = len_xy(d);
        s.dir = s.len > 0 ? Vec3{d.x / s.len, d.y / s.len, 0.0f} : Vec3{1, 0, 0};
        s.d0 = dist_[s.a];
        s.d1 = s.b == 0 ? length_ : dist_[s.b];  // Schlussstück des Rundkurses endet bei der Routenlänge
        if (!(s.d1 > s.d0)) s.d1 = s.d0 + s.len;
        seg_.push_back(s);
    }

    // Bogenlänge der Kurve je Teilstück an kArcSamples + 1 Stellen. smooth_at sucht damit den Kurvenparameter zur
    // Strecke: Der Parameter t läuft auf langen Teilstücken zwischen kurzen Nachbarn sehr ungleich schnell. Mit t
    // gleich dem Streckenanteil lag der Punkt auf TRACKB1003 am Start 8 bis 12 m hinter at(), die KI zielte hinter sich
    // (Karte 3508).
    arc_.assign(seg_.size() * (kArcSamples + 1), 0.0f);
    for (size_t k = 0; k < seg_.size(); ++k) {
        float* arc = &arc_[k * (kArcSamples + 1)];
        Vec3 prev, tan;
        spline(k, 0.0f, prev, tan);
        for (int j = 1; j <= kArcSamples; ++j) {
            Vec3 p;
            spline(k, float(j) / float(kArcSamples), p, tan);
            arc[j] = arc[j - 1] + len_xy(p - prev);
            prev = p;
        }
    }
}

float Route::to_race(float forward_distance) const {
    if (!reverse_) return forward_distance;
    // 0x443a10 und 0x4435e0: rückwärts gilt Länge minus Strecke.
    float d = length_ - forward_distance;
    if (closed_ && d >= length_) d -= length_;
    return d;
}

RouteSample Route::sample_segment(size_t s, float t, Vec3 p) const {
    const Segment& g = seg_[s];
    RouteSample r;
    r.segment = int(s);
    r.point = pts_[g.a] + g.dir * (g.len * t);
    r.distance = to_race(g.d0 + (g.d1 - g.d0) * t);
    r.fraction = r.distance / length_;
    r.tangent = reverse_ ? g.dir * -1.0f : g.dir;
    const Vec3 off = {p.x - r.point.x, p.y - r.point.y, 0.0f};
    r.lateral = dot(off, lateral_axis(r.tangent));
    r.off_route = len_xy(off);
    return r;
}

RouteSample Route::project(Vec3 p) const {
    return project_near(p, -1, 0);
}

RouteSample Route::project_near(Vec3 p, int hint, int window) const {
    const int n = int(seg_.size());
    int lo = 0, hi = n - 1;
    if (hint >= 0) {
        lo = hint - window;
        hi = hint + window;
        if (!closed_) {
            lo = lo < 0 ? 0 : lo;
            hi = hi >= n ? n - 1 : hi;
        }
    }
    size_t best = 0;
    float best_t = 0, best_d2 = -1;
    for (int k = lo; k <= hi; ++k) {
        const size_t s = size_t(((k % n) + n) % n);
        const Segment& g = seg_[s];
        const Vec3 rel = {p.x - pts_[g.a].x, p.y - pts_[g.a].y, 0.0f};
        float t = g.len > 0 ? dot(rel, g.dir) / g.len : 0.0f;
        t = t < 0 ? 0 : (t > 1 ? 1 : t);
        const Vec3 off = rel - g.dir * (g.len * t);
        const float d2 = off.x * off.x + off.y * off.y;
        if (best_d2 < 0 || d2 < best_d2) {
            best = s;
            best_t = t;
            best_d2 = d2;
        }
    }
    return sample_segment(best, best_t, p);
}

void Route::locate(float distance, size_t& s, float& t) const {
    float fd = reverse_ ? length_ - distance : distance;
    if (closed_) {
        fd = std::fmod(fd, length_);
        if (fd < 0) fd += length_;
    } else {
        fd = fd < 0 ? 0 : (fd > length_ ? length_ : fd);
    }
    s = 0;
    while (s + 1 < seg_.size() && fd > seg_[s].d1) ++s;
    const Segment& g = seg_[s];
    t = (fd - g.d0) / (g.d1 - g.d0);
    t = t < 0 ? 0 : (t > 1 ? 1 : t);
}

// Catmull-Rom (Basis wie Spline::InitBasis 0x59c850) auf Teilstück s beim Kurvenparameter t in [0, 1], vorwärts.
void Route::spline(size_t s, float t, Vec3& pos, Vec3& tan) const {
    const Segment& g = seg_[s];
    const size_t n = pts_.size();
    // Nachbarknoten vor a und nach b; offene Enden verdoppeln den Randknoten.
    const size_t before = g.a > 0 ? g.a - 1 : (closed_ ? n - 1 : 0);
    const size_t after = g.b + 1 < n ? g.b + 1 : (closed_ ? (g.b + 1) % n : g.b);
    const Vec3 p0 = pts_[before], p1 = pts_[g.a], p2 = pts_[g.b], p3 = pts_[after];
    const float t2 = t * t, t3 = t2 * t;
    pos = (p1 * 2.0f + (p2 - p0) * t + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * t2 +
           (p1 * 3.0f - p0 - p2 * 3.0f + p3) * t3) *
          0.5f;
    tan = ((p2 - p0) + (p0 * 2.0f - p1 * 5.0f + p2 * 4.0f - p3) * (2.0f * t) +
           (p1 * 3.0f - p0 - p2 * 3.0f + p3) * (3.0f * t2)) *
          0.5f;
    tan.z = 0;
    tan = len_xy(tan) > 0 ? normalize(tan) : g.dir;
}

// Kurvenparameter zum Streckenanteil f auf Teilstück s, über die Bogenlängentabelle (siehe Konstruktor).
float Route::spline_param(size_t s, float f) const {
    const float* arc = &arc_[s * (kArcSamples + 1)];
    const float target = f * arc[kArcSamples];
    if (!(arc[kArcSamples] > 0)) return f;
    int k = 0;
    while (k + 1 < kArcSamples && arc[k + 1] < target) ++k;
    const float span = arc[k + 1] - arc[k];
    const float u = span > 0 ? (target - arc[k]) / span : 0.0f;
    return (float(k) + (u < 0 ? 0 : (u > 1 ? 1 : u))) / float(kArcSamples);
}

RouteSample Route::smooth_at(float distance, float lateral) const {
    size_t s;
    float f;
    locate(distance, s, f);
    Vec3 pos, tan;
    spline(s, spline_param(s, f), pos, tan);
    RouteSample r = sample_segment(s, f, pos);
    r.tangent = reverse_ ? tan * -1.0f : tan;
    r.point = pos + lateral_axis(r.tangent) * lateral;
    r.lateral = lateral;
    r.off_route = std::fabs(lateral);
    return r;
}

RouteSample Route::at(float distance, float lateral) const {
    size_t s;
    float t;
    locate(distance, s, t);
    const Segment& g = seg_[s];
    RouteSample r = sample_segment(s, t, pts_[g.a] + g.dir * (g.len * t));
    r.point = r.point + lateral_axis(r.tangent) * lateral;
    r.lateral = lateral;
    r.off_route = std::fabs(lateral);
    return r;
}

bool road_ahead(const Route& route, Vec3 from, float meters, RoadPoint& out) {
    constexpr float kOnRoute = 20.0f;
    const RouteSample here = route.project(from);
    if (here.off_route > kOnRoute) return false;
    float d = here.distance + meters;
    if (d > route.length()) d = route.closed() ? d - route.length() : route.length();
    const RouteSample there = route.at(d);
    out = {there.point, lateral_axis(there.tangent)};
    return true;
}

float Route::wrap_distance(float a, float b) const {
    float d = a - b;
    if (closed_) {
        if (d < length_ * -0.5f)
            d += length_;
        else if (d > length_ * 0.5f)
            d -= length_;
    }
    return d;
}

float Route::node_distance(size_t i) const {
    return to_race(dist_[i]);
}

Vec3 Route::node_tangent(size_t i) const {
    const size_t n = pts_.size();
    if (!reverse_) {
        // Teilstück ab i; beim letzten Knoten einer offenen Route das davor.
        const size_t s = (!closed_ && i + 1 >= n) ? n - 2 : i;
        return seg_[s].dir;
    }
    // Rückwärts führt die Fahrt von i nach i-1: Gegenrichtung des Teilstücks, das bei i endet.
    const size_t s = i == 0 ? (closed_ ? seg_.size() - 1 : 0) : i - 1;
    return seg_[s].dir * -1.0f;
}

RouteSample RouteCursor::update(const Route& route, Vec3 p) {
    const Vec3 jump = {p.x - last_.x, p.y - last_.y, 0.0f};
    RouteSample r;
    if (segment_ < 0 || std::sqrt(dot(jump, jump)) > kCursorJump) {
        r = route.project(p);
    } else {
        // Wie 0x443a10 nur in der Nachbarschaft suchen. Landet der Treffer am Rand des Fensters, war der Schritt
        // größer als das Fenster: dann doch global (eigene Ergänzung, das Spiel geht nur einen Knoten weiter).
        constexpr int kWindow = 3;
        r = route.project_near(p, segment_, kWindow);
        const int n = int(route.segment_count());
        const int lo = ((segment_ - kWindow) % n + n) % n, hi = (segment_ + kWindow) % n;
        if (n > 2 * kWindow + 1 && (r.segment == lo || r.segment == hi)) r = route.project(p);
    }
    segment_ = r.segment;
    last_ = p;
    return r;
}

}  // namespace nfsu
