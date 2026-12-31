#include "game/racing_line.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

#include "core/sim_math.h"

namespace nfsu {
namespace {

constexpr float kStation = 5.0f;        // m between the stations
constexpr float kLateral = 1.5f;        // m between the candidates
constexpr int kMaxShift = 3;            // largest move across per station, in candidates (about 40 degrees)
constexpr float kBendCost = 1.5f;       // penalty per (change of the move across)²: keeps the line straight
constexpr float kAirDistance = 120.0f;  // m after a crest without the full brake
constexpr float kSide = 1.3f;           // m, half the width of the pieces to the neighbour
constexpr float kStepUp = 2.0f;         // m: the ground may rise this much per station
constexpr float kStepDown = 3.5f;       // m: and fall this much (crests, jumps)
constexpr float kProbeUp = 0.8f;        // m above the ground: sphere for the distance to the wall
constexpr float kSweepUp = 0.7f;        // m above the ground: piece to the neighbour

struct Field {
    const TrackCollision& col;
    std::vector<const TrackZone*> zones;  // reset zones of this direction
    float zone_margin = 0;
    mutable std::vector<SphereContact> contacts;

    bool ground(float x, float y, float near_z, float& z) const {
        SurfaceHit hit;
        if (!col.surface_at(x, y, near_z + kStepUp, hit) || hit.height < near_z - kStepDown) return false;
        z = hit.height;
        return true;
    }
    bool clear(const Vec3& p, float radius) const {
        const float m = zone_margin;
        for (const TrackZone* z : zones) {  // 0x427ed0: z_limit 0 always holds, else only below it
            if (z->z_limit != 0.0f && p.z >= z->z_limit) continue;
            if (z->contains(p.x, p.y)) return false;
            if (m > 0 && (z->contains(p.x + m, p.y) || z->contains(p.x - m, p.y) || z->contains(p.x, p.y + m) ||
                          z->contains(p.x, p.y - m)))
                return false;
        }
        return col.sphere_contacts({p.x, p.y, p.z + kProbeUp}, radius, polygon_kind::Wall, contacts) == 0;
    }
    // Three pieces the width of a car: else thin posts between two stations stand unnoticed beside the middle.
    bool open(const Vec3& a, const Vec3& b) const {
        const Vec3 d = normalize(Vec3{b.x - a.x, b.y - a.y, 0.0f});
        for (const float side : {0.0f, kSide, -kSide}) {
            const Vec3 shift{-d.y * side, d.x * side, kSweepUp};
            SegmentHit hit;
            if (col.sweep(a + shift, b + shift, polygon_kind::Wall, hit)) return false;
        }
        return true;
    }
};

float length_xy(Vec3 v) {
    return std::sqrt(v.x * v.x + v.y * v.y);
}

// State of the search: candidate j of a station and the move across it was reached with.
struct State {
    float cost = FLT_MAX;
    int from = -1;  // move across of the predecessor (index 0..2 * kMaxShift)
};

}  // namespace

LineSettings measure_line_settings(const CarInfo& info, float share) {
    constexpr float kSpeed = 35.0f, kStep = 1.0f / 60.0f;
    const FlatGround flat(0);
    float lateral = 0;
    for (const float steer : {0.2f, 0.4f, 0.7f, 1.0f}) {
        Vehicle car(info, flat);
        car.glide({0, 0, 0}, 0, kSpeed);
        float sum = 0;
        for (int i = 0; i < 150; ++i) {
            VehicleControls c;
            c.throttle = car.speed() < kSpeed ? 1.0f : 0.0f;
            c.steer = steer;
            const Vec3 a = car.velocity();
            car.step(c, kStep);
            const Vec3 b = car.velocity();
            if (i >= 60)
                sum += std::fabs(sim::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)) / kStep * car.speed();
        }
        if (car.speed() > 0.7f * kSpeed)
            lateral = std::max(lateral, sum / 90.0f);  // a car that broke away does not count
    }
    Vehicle car(info, flat);
    car.glide({0, 0, 0}, 0, kSpeed);
    VehicleControls brake;
    brake.brake = 1;
    float t = 0;
    while (car.speed() > 0.5f * kSpeed && t < 20.0f) car.step(brake, kStep), t += kStep;

    LineSettings s;
    s.lateral_accel = share * lateral;
    s.brake_decel = share * 0.5f * kSpeed / t;
    s.max_speed = car.theoretical_top_speed();
    return s;
}

void set_line_speeds(RacingLine& line, const LineSettings& settings) {
    std::vector<LinePoint>& pts = line.points;
    const int n = int(pts.size());
    for (LinePoint& p : pts) p.speed = settings.max_speed;
    // Speed from the radius of the bend (change of direction over about 24 m), then the braking distance backwards.
    constexpr int kArm = 3;
    for (int i = 0; i < n; ++i) {
        const Vec3 a = pts[size_t(std::max(0, i - kArm))].pos, p = pts[size_t(i)].pos,
                   b = pts[size_t(std::min(n - 1, i + kArm))].pos;
        const Vec3 in = p - a, out = b - p;
        const float li = length_xy(in), lo = length_xy(out);
        if (li < 1.0f || lo < 1.0f) continue;
        const float turn = std::fabs(sim::atan2(in.x * out.y - in.y * out.x, in.x * out.x + in.y * out.y));
        const float curvature = turn / (0.5f * (li + lo));
        if (curvature > 1e-4f)
            pts[size_t(i)].speed = std::min(settings.max_speed, std::sqrt(settings.lateral_accel / curvature));
    }
    // Over crests the car lifts off and cannot brake: after a bend of the slope downwards only a part of the
    // deceleration holds for 120 m.
    std::vector<float> decel(size_t(n), settings.brake_decel);
    auto slope = [&](int i) {
        const Vec3 d = pts[size_t(i + 1)].pos - pts[size_t(i)].pos;
        return d.z / std::max(1.0f, length_xy(d));
    };
    for (int i = 2; i + 2 < n; ++i)
        if (slope(i - 2) - slope(i + 1) > 0.1f)
            for (int k = i; k < std::min(n, i + int(kAirDistance / kStation)); ++k) decel[size_t(k)] = 2.0f;
    for (int i = n - 2; i >= 0; --i) {
        const float ds = length_xy(pts[size_t(i + 1)].pos - pts[size_t(i)].pos);
        const float next = pts[size_t(i + 1)].speed;
        pts[size_t(i)].speed = std::min(pts[size_t(i)].speed, std::sqrt(next * next + 2.0f * decel[size_t(i)] * ds));
    }
}

namespace {

constexpr int kShifts = 2 * kMaxShift + 1;

// Candidate of the previous station that the move across `shift` into candidate j comes from.
int previous_slot(int j, int shift) {
    return j - (shift - kMaxShift);
}

// Candidate j of the station being connected. Its distance to the wall holds for every way into it as long as the
// ground stays on the level where it was checked.
struct Candidate {
    Vec3 flat;
    float lateral = 0;  // m across the route
    int clear = -1;     // distance to the wall, checked only when needed
    float clear_z = 0;
};

// The search for the line: stations every kStation m along the route, candidates every kLateral m across it, and per
// candidate the shift it was reached with (State).
struct LineSearch {
    LineSearch(const Route& r, const Field& f, const LineSettings& s, float from_m, float to_m)
        : route(r),
          field(f),
          settings(s),
          from(from_m),
          stations(std::max(2, int((to_m - from_m) / kStation) + 1)),
          half(int(s.half_width / kLateral)),
          width(2 * half + 1),
          states(size_t(stations) * width * kShifts),
          height(size_t(stations) * width * kShifts, 0.0f),
          prev_flat(width),
          cur_flat(width),
          best(width, FLT_MAX),
          next_best(width, FLT_MAX) {}

    size_t index(int i, int j, int s) const { return (size_t(i) * width + j) * kShifts + s; }
    State& state(int i, int j, int s) { return states[index(i, j, s)]; }
    Vec3 flat_at(int i, int j) const {
        return route.smooth_at(from + float(i) * kStation, float(j - half) * kLateral).point;
    }
    void begin(Vec3 start);
    bool connect(int i);
    bool connect_candidate(int i, int j);
    float connect_shift(int i, int j, int m, Candidate& candidate);
    bool reach(const Vec3& a, Candidate& candidate, float& z) const;
    void carry_over(int i);
    void trace_back(Vec3 start, RacingLine& line);

    const Route& route;
    const Field& field;
    const LineSettings& settings;
    float from = 0;
    int stations = 0;
    int half = 0;
    int width = 0;
    int start_slot = 0;
    std::vector<State> states;
    // Ground height per state. Before there was one height per candidate (that of the cheapest connection), but the
    // traced way could come over another predecessor: at bridges the line jumped from one level to the other in one
    // step (TRACKB1003 at (962, 351): z 52 to 40, card 3514).
    std::vector<float> height;
    std::vector<Vec3> prev_flat, cur_flat;  // point of each candidate of the previous station and of this one
    std::vector<float> best, next_best;     // cheapest state per candidate
};

// Station 0: only the start point (the ground under the car). Station 0 of prev_flat is the start point itself.
void LineSearch::begin(Vec3 start) {
    const RouteSample here = route.project(start);
    start_slot = std::clamp(half + int(std::lround(here.lateral / kLateral)), 0, width - 1);
    state(0, start_slot, kMaxShift).cost = 0.0f;
    height[index(0, start_slot, kMaxShift)] = start.z;
    for (int j = 0; j < width; ++j) prev_flat[size_t(j)] = flat_at(0, j);
    if (!settings.free_start) prev_flat[size_t(start_slot)] = start;
    best[size_t(start_slot)] = 0.0f;
    if (!settings.free_start) return;
    // Every free candidate across the start point at its height, 2 points of cost per metre of distance. Else a start
    // place close to a wall blocked the connection (TRACKB1008 backwards, rearmost start place).
    for (int j = 0; j < width; ++j) {
        float z = 0;
        const Vec3 flat = prev_flat[size_t(j)];
        if (j != start_slot &&
            (!field.ground(flat.x, flat.y, start.z, z) || !field.clear({flat.x, flat.y, z}, settings.clearance)))
            continue;
        if (j == start_slot && !field.ground(flat.x, flat.y, start.z, z)) z = start.z;
        const float cost = 2.0f * kLateral * float(std::abs(j - start_slot));
        state(0, j, kMaxShift).cost = cost;
        height[index(0, j, kMaxShift)] = z;
        best[size_t(j)] = cost;
    }
}

// Station i from station i - 1; false when no candidate can be reached.
bool LineSearch::connect(int i) {
    std::fill(next_best.begin(), next_best.end(), FLT_MAX);
    bool any = false;
    for (int j = 0; j < width; ++j)
        if (connect_candidate(i, j)) any = true;
    return any;
}

bool LineSearch::connect_candidate(int i, int j) {
    bool any = false;
    Candidate candidate{flat_at(i, j), float(j - half) * kLateral};
    cur_flat[size_t(j)] = candidate.flat;
    for (int m = 0; m < kShifts; ++m) {
        const int k = previous_slot(j, m);
        if (k < 0 || k >= width || best[size_t(k)] == FLT_MAX) continue;
        const float cost = connect_shift(i, j, m, candidate);
        if (cost < next_best[size_t(j)]) {
            next_best[size_t(j)] = cost;
            any = true;
        }
    }
    return any;
}

// The cheapest way into state (i, j, m) from the states of its predecessor; returns its cost.
float LineSearch::connect_shift(int i, int j, int m, Candidate& candidate) {
    const int k = previous_slot(j, m);
    const Vec3 flat = candidate.flat;
    State& target = state(i, j, m);
    // Per state of the predecessor at its height; mostly all of them are on the same level, then the last result holds.
    bool have = false, ok = false;
    float last_az = 0, z = 0;
    for (int prev = 0; prev < kShifts; ++prev) {
        const State& p = state(i - 1, k, prev);
        if (p.cost == FLT_MAX) continue;
        const Vec3 a{prev_flat[size_t(k)].x, prev_flat[size_t(k)].y, height[index(i - 1, k, prev)]};
        if (!have || std::fabs(a.z - last_az) > 0.3f) {
            have = true;
            last_az = a.z;
            ok = reach(a, candidate, z);
        }
        if (!ok) continue;
        const float step = length_xy(Vec3{flat.x, flat.y, z} - a) + 0.004f * std::fabs(candidate.lateral);
        const float bend = float(m - prev);
        const float cost = p.cost + step + kBendCost * bend * bend;
        if (cost < target.cost) {
            target = {cost, prev};
            height[index(i, j, m)] = z;
        }
    }
    return target.cost;
}

// Ground under the candidate near the height of point a (z), clear of the walls and reachable from a in a straight
// piece.
bool LineSearch::reach(const Vec3& a, Candidate& candidate, float& z) const {
    const Vec3 flat = candidate.flat;
    if (!field.ground(flat.x, flat.y, a.z, z)) return false;
    const Vec3 pos{flat.x, flat.y, z};
    if (candidate.clear < 0 || std::fabs(z - candidate.clear_z) > 0.5f)
        candidate.clear = field.clear(pos, settings.clearance), candidate.clear_z = z;
    return candidate.clear && field.open(a, pos);
}

// No connection: every reached candidate goes on straight, at a high cost.
void LineSearch::carry_over(int i) {
    for (int j = 0; j < width; ++j) {
        if (best[size_t(j)] == FLT_MAX) continue;
        const Vec3 pos = cur_flat[size_t(j)];
        State& target = state(i, j, kMaxShift);
        for (int prev = 0; prev < kShifts; ++prev) {
            const State& p = state(i - 1, j, prev);
            if (p.cost == FLT_MAX || p.cost + 1000.0f >= target.cost) continue;
            target = {p.cost + 1000.0f, prev};
            float z = height[index(i - 1, j, prev)];
            field.ground(pos.x, pos.y, z, z);
            height[index(i, j, kMaxShift)] = z;
        }
        next_best[size_t(j)] = target.cost;
    }
}

// From the best end back to the start.
void LineSearch::trace_back(Vec3 start, RacingLine& line) {
    int slot = 0, shift = 0;
    for (int j = 0; j < width; ++j)
        for (int s = 0; s < kShifts; ++s) {
            const float cost = state(stations - 1, j, s).cost, best_cost = state(stations - 1, slot, shift).cost;
            if (cost == FLT_MAX) continue;
            // Circuit: the reachable end closest across to the start, else the cheapest.
            const bool better = settings.end_at_start
                                    ? (best_cost == FLT_MAX || std::abs(j - start_slot) < std::abs(slot - start_slot) ||
                                       (j == slot && cost < best_cost))
                                    : cost < best_cost;
            if (better) slot = j, shift = s;
        }
    line.points.resize(size_t(stations));
    for (int i = stations - 1; i >= 0; --i) {
        Vec3 pos = i == 0 && !settings.free_start ? start : flat_at(i, slot);
        pos.z = height[index(i, slot, shift)];
        line.points[size_t(i)] = {pos, from + float(i) * kStation, settings.max_speed};
        if (i == 0) break;
        const int previous = state(i, slot, shift).from;
        slot = std::clamp(previous_slot(slot, shift), 0, width - 1);
        shift = previous < 0 ? kMaxShift : previous;
    }
}

// Smoothing towards small curvature (not towards a short way): every point is pulled to where the second differences
// are smallest, coarse (far neighbours) to fine, as long as ground, distance to the wall and the pieces to the
// neighbours fit.
struct LineSmoothing {
    std::vector<LinePoint>& pts;
    const Field& field;
    float clearance = 0;
    // A point whose neighbours have not moved since it was checked last would come to the same result: it is skipped
    // (the same result, but points along a wall are not checked 200 times).
    std::vector<unsigned> moved, checked;
    unsigned tick = 1;

    bool pass(int reach);
    bool up_to_date(int i, int r) const;
    bool pull(int i, int r);
};

// One pass over the points with neighbours up to reach away; false when nothing moved.
bool LineSmoothing::pass(int reach) {
    const int n = int(pts.size());
    bool any = false;
    for (int i = 1; i < n - 1; ++i) {
        const int r = std::min({reach, i, n - 1 - i});
        if (up_to_date(i, r)) continue;
        checked[size_t(i)] = ++tick;
        if (pull(i, r)) any = true;
    }
    return any;
}

bool LineSmoothing::up_to_date(int i, int r) const {
    const int n = int(pts.size());
    unsigned latest = moved[size_t(i)];
    for (const int k : {i - 2 * r, i - r, i - 1, i + 1, i + r, i + 2 * r})
        latest = std::max(latest, moved[size_t(std::clamp(k, 0, n - 1))]);
    return checked[size_t(i)] > latest;
}

// Point i half the way to where the second differences over its neighbours r and 2r away are smallest; false when it
// stays.
bool LineSmoothing::pull(int i, int r) {
    const int n = int(pts.size());
    auto at = [&](int k) { return pts[size_t(std::clamp(k, 0, n - 1))].pos; };
    const Vec3 a = at(i - r), b = at(i + r), aa = at(i - 2 * r), bb = at(i + 2 * r);
    const Vec3 old = pts[size_t(i)].pos;
    const Vec3 move{(4.0f * (a.x + b.x) - aa.x - bb.x) / 6.0f - old.x,
                    (4.0f * (a.y + b.y) - aa.y - bb.y) / 6.0f - old.y, 0.0f};
    if (length_xy(move) < 0.05f) return false;
    Vec3 p{old.x + move.x * 0.5f, old.y + move.y * 0.5f, old.z};
    if (!field.ground(p.x, p.y, old.z, p.z)) return false;
    if (!field.clear(p, clearance) || !field.open(pts[size_t(i - 1)].pos, p) || !field.open(p, pts[size_t(i + 1)].pos))
        return false;
    pts[size_t(i)].pos = p;
    moved[size_t(i)] = ++tick;
    return true;
}

void smooth_line(std::vector<LinePoint>& pts, const Field& field, float clearance) {
    const size_t n = pts.size();
    LineSmoothing smoothing{pts, field, clearance, std::vector<unsigned>(n, 1), std::vector<unsigned>(n, 0)};
    for (const int reach : {12, 8, 6, 4, 3, 2, 1}) {
        for (int pass = 0; pass < 200; ++pass)
            if (!smoothing.pass(reach)) break;  // nothing moved: more passes would come to the same result
        std::fill(smoothing.checked.begin(), smoothing.checked.end(), 0u);  // a new reach: other neighbours
    }
}

}  // namespace

RacingLine build_racing_line(const Route& route, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                             Vec3 start, float from, float to, const LineSettings& settings) {
    Field field{collision, {}, settings.zone_margin, {}};
    const int selector = route.reverse() ? 1 : 0;  // as Race::find_zone
    for (const TrackZone& z : zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) && (z.selector == -1 || z.selector == selector))
            field.zones.push_back(&z);
    RacingLine line;
    LineSearch search(route, field, settings, from, to);
    search.begin(start);
    for (int i = 1; i < search.stations; ++i) {
        if (!search.connect(i)) {
            // No connection: carry the state over (unchanged across) and report the place.
            line.blocked.push_back(from + float(i) * kStation);
            search.carry_over(i);
        }
        search.best.swap(search.next_best);
        search.prev_flat.swap(search.cur_flat);
    }
    search.trace_back(start, line);
    smooth_line(line.points, field, settings.clearance);
    set_line_speeds(line, settings);
    return line;
}

float resolve_track_contacts(const TrackCollision& collision, Vehicle& v, std::vector<SphereContact>& scratch,
                             int& contacts) {
    v.meet_road(collision);
    float impact = 0;
    // Flag 2 walls only. Two passes for corners, each takes the deepest contact, because two neighbouring quads report
    // every seam (module-collision.md). The sphere around the hull only finds the polygons near the car.
    for (int pass = 0; pass < 2; ++pass) {
        collision.sphere_contacts(v.center_of_mass(), v.hull_radius(), polygon_kind::Wall, scratch);
        Vehicle::WallContact deepest, hit;
        for (const SphereContact& c : scratch) {
            const CollisionPolygon& p = collision.data().polygons()[c.polygon];
            if (v.wall_contact(p.v, p.vertex_count, p.normal, hit) && hit.depth > deepest.depth) deepest = hit;
        }
        if (deepest.depth <= 0) break;
        impact =
            (std::max)(impact, v.resolve_contact(deepest.normal, deepest.depth, &deepest.point, {deepest.upright, 0}));
        ++contacts;
    }
    return impact;
}

int nearest_line_point(const RacingLine& line, Vec3 p, int from, bool closed) {
    const int n = int(line.points.size());
    auto wrap = [&](int i) { return closed ? ((i % n) + n) % n : std::clamp(i, 0, n - 1); };
    auto gap = [&](int i) {
        const Vec3 d = line.points[size_t(i)].pos - p;
        return d.x * d.x + d.y * d.y;
    };
    int best = wrap(from - 3);
    for (int k = from - 2; k < from + 8; ++k)  // höchstens 40 m voraus: keine Abkürzung quer
        if (gap(wrap(k)) < gap(best)) best = wrap(k);
    return best;
}

VehicleControls follow_racing_line(const RacingLine& line, const Vehicle& car, int index, float offset, float pace,
                                   bool closed) {
    const std::vector<LinePoint>& pts = line.points;
    const int n = int(pts.size());
    auto wrap = [&](int i) { return closed ? ((i % n) + n) % n : std::clamp(i, 0, n - 1); };
    const float speed = car.forward_speed();
    // Die Linie ist schon glatt: kurz vorausschauen, sonst schneidet das Auto Ecken in die Wand.
    const float lookahead = 6.0f + std::fabs(speed) * 0.25f;
    int aim = wrap(index + std::max(1, int(std::lround(lookahead / kStation))));
    if (aim == 0) aim = 1;
    const Vec3 ahead = pts[size_t(aim)].pos - pts[size_t(aim - 1)].pos;
    const Vec3 left = normalize({-ahead.y, ahead.x, 0.0f});
    const Vec3 target = pts[size_t(aim)].pos + left * offset;
    const Vec3 fwd = normalize({car.forward().x, car.forward().y, 0.0f});
    const Vec3 to{target.x - car.position().x, target.y - car.position().y, 0.0f};

    VehicleControls c;
    c.steer = std::clamp(sim::atan2(fwd.x * to.y - fwd.y * to.x, dot(fwd, to)) / 0.35f, -1.0f, 1.0f);
    // Erlaubtes Tempo kurz voraus (Reaktionszeit der Pedale).
    const int react = wrap(index + int(std::fabs(speed) * 0.2f / kStation));
    const float allowed = pace * std::min(pts[size_t(index)].speed, pts[size_t(react)].speed);
    const float diff = std::max(8.0f, allowed) - speed;
    c.brake = diff < -1.0f ? std::clamp(-diff * 0.3f, 0.0f, 1.0f) : 0.0f;
    c.throttle = c.brake > 0 ? 0.0f : std::clamp(diff * 0.5f + 0.5f, 0.0f, 1.0f);
    // Nitro auf Geraden (die Physik zündet einmal je Druck).
    c.nitrous = pace >= 1.0f && car.nitrous_left() > 0 && !car.nitrous_on() && car.gear() >= 2 &&
                car.wheels_on_ground() == 4 && std::fabs(c.steer) < 0.15f && diff > 8.0f;
    return c;
}

LineDriver::LineDriver(RacingLine line, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                       bool reverse, float finish)
    : line_(std::move(line)), collision_(collision), finish_(finish) {
    for (const TrackZone& z : zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) &&
            (z.selector == -1 || z.selector == (reverse ? 1 : 0)))
            zones_.push_back(z);
}

void LineDriver::avoid(const std::vector<Box3>& obstacles) {
    constexpr float kNear = 25.0f;  // m, more than a line point's distance to the next plus the widest lane
    obstacles_.assign(line_.points.size(), {});
    for (size_t i = 0; i < line_.points.size(); ++i) {
        const Vec3 p = line_.points[i].pos;
        for (const Box3& box : obstacles) {
            const float dx = std::max({box.lo.x - p.x, p.x - box.hi.x, 0.0f});
            const float dy = std::max({box.lo.y - p.y, p.y - box.hi.y, 0.0f});
            if (dx * dx + dy * dy < kNear * kNear) obstacles_[i].push_back(box);
        }
    }
}

bool LineDriver::touches_obstacle(const Vehicle& car, int index) const {
    if (obstacles_.empty()) return false;
    // The car as three discs along its length, a hand's breadth wider than it is.
    constexpr float kSpare = 0.2f, kHeight = 2.0f;  // m
    const Vec3 size = car.info().dimensions;
    const float radius = std::min(size.x, size.y) * 0.5f + kSpare;
    const float reach = std::max(size.x, size.y) * 0.5f - radius;
    const Vec3 centre = car.position(), forward = car.forward();
    for (const Box3& box : obstacles_[size_t(index)]) {
        if (box.lo.z > centre.z + kHeight || box.hi.z < centre.z - kHeight) continue;
        for (const float along : {-reach, 0.0f, reach}) {
            const Vec3 p = centre + forward * along;
            const float dx = std::max({box.lo.x - p.x, p.x - box.hi.x, 0.0f});
            const float dy = std::max({box.lo.y - p.y, p.y - box.hi.y, 0.0f});
            if (dx * dx + dy * dy < radius * radius) return true;
        }
    }
    return false;
}

void LineDriver::plan(const Vehicle& start, int start_index, float horizon) {
    constexpr float kDt = 1.0f / 60.0f;  // RaceSimulation::kStep
    constexpr int kHold = 12;            // 0,2 s je Entscheidung
    constexpr size_t kBeam = 24;
    constexpr float kObstaclePenalty = 2.0f;  // m of progress per physics step
    constexpr float kOffsets[] = {0.0f, -2.5f, 2.5f};
    constexpr float kPaces[] = {1.4f, 1.15f, 0.9f, 0.65f};
    constexpr int kPaceCount = int(sizeof(kPaces) / sizeof(float));
    constexpr int kActions = int(sizeof(kOffsets) / sizeof(float)) * kPaceCount;

    struct Ride {
        Vehicle car;
        int index;
        float penalty;
        int step;  // Eintrag in history
        float score;
        int key;  // Ort quer und Tempo, für die Vielfalt im Strahl
    };
    struct Step {
        int parent, action;
    };
    std::vector<Step> history;
    std::vector<Ride> beam = {{start, start_index, 0.0f, -1, 0.0f, 0}};
    std::vector<Ride> next;
    std::vector<SphereContact> scratch;
    const int n = int(line_.points.size());
    const float finish = finish_ - line_.points.front().distance + 15.0f;
    const float goal = std::min(finish, float(start_index) * kStation + horizon);
    to_finish_ = goal >= finish;
    int done = -1;
    float best_progress = 0;
    int stalled = 0;
    for (int round = 0; round < 3000 && done < 0 && stalled < 100; ++round) {
        next.clear();
        float round_best = best_progress;
        for (const Ride& ride : beam) {
            for (int a = 0; a < kActions; ++a) {
                Ride r{ride.car, ride.index, ride.penalty, -1, 0.0f, 0};
                const float offset = kOffsets[a / kPaceCount], pace = kPaces[a % kPaceCount];
                bool dead = false;
                for (int k = 0; k < kHold && !dead; ++k) {
                    r.index = nearest_line_point(line_, r.car.position(), r.index);
                    r.car.step(follow_racing_line(line_, r.car, r.index, offset, pace), kDt);
                    int contacts = 0;
                    const float impact = resolve_track_contacts(collision_, r.car, scratch, contacts);
                    r.penalty += 0.1f * float(contacts) + 0.5f * impact;
                    if (touches_obstacle(r.car, r.index)) r.penalty += kObstaclePenalty;
                    dead = r.car.velocity().z < -25.0f && r.car.wheels_on_ground() == 0;
                }
                const Vec3 p = r.car.position();
                for (const TrackZone& z : zones_)
                    dead = dead || ((z.z_limit == 0.0f || p.z < z.z_limit) && z.contains(p.x, p.y));
                if (dead) continue;
                r.index = nearest_line_point(line_, p, r.index);
                const LinePoint& at = line_.points[size_t(r.index)];
                const Vec3 along = normalize(line_.points[size_t(std::min(r.index + 1, n - 1))].pos -
                                             line_.points[size_t(std::max(r.index - (r.index + 1 >= n), 0))].pos);
                const Vec3 miss = p - at.pos;
                const float lateral = miss.x * -along.y + miss.y * along.x;
                const float progress = float(r.index) * kStation + dot(along, miss);
                r.penalty += 0.2f * std::max(0.0f, std::fabs(lateral) - 6.0f);
                // Fortschritt zählt, dazu ein Ausblick über das Tempo; Übertempo gegenüber der Linie kostet.
                const float speed = r.car.speed();
                r.score = progress + 0.7f * std::min(speed, 1.2f * at.speed) -
                          0.5f * std::max(0.0f, speed - 1.3f * at.speed) - r.penalty;
                r.key = (int(std::floor(lateral / 2.0f)) + 64) * 256 + int(speed / 4.0f);
                r.step = int(history.size());
                history.push_back({ride.step, a});
                if (progress >= goal) done = r.step;
                round_best = std::max(round_best, progress);
                next.push_back(std::move(r));
            }
        }
        if (next.empty()) break;  // jede Fahrt endet im Aus
        if (round_best > best_progress + 1.0f)
            stalled = 0, best_progress = round_best;
        else
            ++stalled;
        std::vector<int> order(next.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = int(i);
        std::stable_sort(order.begin(), order.end(),
                         [&](int a, int b) { return next[size_t(a)].score > next[size_t(b)].score; });
        beam.clear();
        std::vector<int> keys;
        for (const int i : order) {
            const int key = next[size_t(i)].key;
            if (std::count(keys.begin(), keys.end(), key) >= 2) continue;
            keys.push_back(key);
            beam.push_back(next[size_t(i)]);
            if (beam.size() == kBeam) break;
        }
    }
    // Ohne Ziel die beste Fahrt, die am weitesten kam.
    int step = done >= 0 ? done : (beam.empty() ? -1 : beam.front().step);
    std::vector<int> actions;
    for (; step >= 0; step = history[size_t(step)].parent) actions.push_back(history[size_t(step)].action);
    std::reverse(actions.begin(), actions.end());
    // Die Eingaben je Physikschritt noch einmal erzeugen: derselbe Weg wie in der Suche.
    plan_.clear();
    at_ = 0;
    Vehicle car = start;
    int index = start_index;
    for (const int a : actions) {
        const float offset = kOffsets[a / kPaceCount], pace = kPaces[a % kPaceCount];
        for (int k = 0; k < kHold; ++k) {
            index = nearest_line_point(line_, car.position(), index);
            const VehicleControls c = follow_racing_line(line_, car, index, offset, pace);
            plan_.push_back({c, car.position(), index});
            car.step(c, kDt);
            int contacts = 0;
            resolve_track_contacts(collision_, car, scratch, contacts);
        }
        index = nearest_line_point(line_, car.position(), index);
    }
}

VehicleControls LineDriver::drive(const Vehicle& car) {
    // The plan knows only the walls. A street prop it could not avoid pushes the car off it, from there the drive needs
    // a new one, piece by piece: planning the whole rest after every bump takes minutes.
    constexpr float kOffPlan = 0.5f;                    // m
    constexpr float kWholeWay = 1e9f, kPiece = 600.0f;  // m
    if (plan_.empty() && at_ == 0) plan(car, 0, kWholeWay);
    const bool used_up = at_ >= plan_.size();
    const PlannedStep* now = used_up ? (plan_.empty() ? nullptr : &plan_.back()) : &plan_[at_];
    if (now) {
        const Vec3 off = car.position() - now->position;
        if (used_up ? !to_finish_ : dot(off, off) > kOffPlan * kOffPlan) {
            plan(car, nearest_line_point(line_, car.position(), now->index), kPiece);
            // Its last third looks only at the speed there, not at the bend behind it.
            if (!to_finish_) plan_.resize(plan_.size() * 2 / 3);
        }
    }
    if (at_ < plan_.size()) return plan_[at_++].controls;
    VehicleControls stop;  // the drive is over
    stop.brake = 1;
    return stop;
}

}  // namespace nfsu
