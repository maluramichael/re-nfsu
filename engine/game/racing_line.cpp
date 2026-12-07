#include "game/racing_line.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace nfsu {
namespace {

constexpr float kStation = 5.0f;        // m zwischen den Stationen
constexpr float kHalfWidth = 70.0f;     // m Suchbreite je Seite (die Route liegt bis rund 50 m neben der Straße)
constexpr float kLateral = 1.5f;        // m zwischen den Kandidaten
constexpr int kMaxShift = 3;            // größte Querbewegung je Station in Kandidaten (rund 40 Grad)
constexpr float kBendCost = 1.5f;       // Strafe je (Änderung der Querbewegung)²: hält die Linie gerade
constexpr float kAirDistance = 120.0f;  // m nach einer Kuppe ohne volle Bremse
constexpr float kSide = 1.3f;           // m halbe Breite für die Strecken zum Nachbarn
constexpr float kStepUp = 2.0f;         // m: so viel darf der Boden je Station steigen
constexpr float kStepDown = 3.5f;       // m: so viel darf er fallen (Kuppen, Sprünge)
constexpr float kProbeUp = 0.8f;        // m über dem Boden: Kugel für den Wandabstand
constexpr float kSweepUp = 0.7f;        // m über dem Boden: Strecke zum Nachbarn

struct Field {
    const TrackCollision& col;
    std::vector<const TrackZone*> zones;  // Rücksetzzonen dieser Richtung
    mutable std::vector<SphereContact> contacts;

    bool ground(float x, float y, float near_z, float& z) const {
        SurfaceHit hit;
        if (!col.surface_at(x, y, near_z + kStepUp, hit) || hit.height < near_z - kStepDown) return false;
        z = hit.height;
        return true;
    }
    bool clear(const Vec3& p, float radius) const {
        for (const TrackZone* z : zones)  // 0x427ed0: z_limit 0 gilt immer, sonst nur darunter
            if ((z->z_limit == 0.0f || p.z < z->z_limit) && z->contains(p.x, p.y)) return false;
        return col.sphere_contacts({p.x, p.y, p.z + kProbeUp}, radius, polygon_kind::Wall, contacts) == 0;
    }
    // Drei Strecken in Autobreite: dünne Pfosten stehen sonst zwischen zwei Stationen unbemerkt neben der Mitte.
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

// Zustand der Suche: Kandidat j einer Station und die Querbewegung, mit der er erreicht wurde.
struct State {
    float cost = FLT_MAX;
    int from = -1;  // Querbewegung des Vorgängers (Index 0..2 * kMaxShift)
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
                sum += std::fabs(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)) / kStep * car.speed();
        }
        if (car.speed() > 0.7f * kSpeed) lateral = std::max(lateral, sum / 90.0f);  // ausgebrochen zählt nicht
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
    // Tempo aus dem Kurvenradius (Richtungsänderung über rund 24 m), dann rückwärts der Bremsweg.
    constexpr int kArm = 3;
    for (int i = 0; i < n; ++i) {
        const Vec3 a = pts[size_t(std::max(0, i - kArm))].pos, p = pts[size_t(i)].pos,
                   b = pts[size_t(std::min(n - 1, i + kArm))].pos;
        const Vec3 in = p - a, out = b - p;
        const float li = length_xy(in), lo = length_xy(out);
        if (li < 1.0f || lo < 1.0f) continue;
        const float turn = std::fabs(std::atan2(in.x * out.y - in.y * out.x, in.x * out.x + in.y * out.y));
        const float curvature = turn / (0.5f * (li + lo));
        if (curvature > 1e-4f)
            pts[size_t(i)].speed = std::min(settings.max_speed, std::sqrt(settings.lateral_accel / curvature));
    }
    // Über Kuppen hebt das Auto ab und kann nicht bremsen: nach einem Knick der Steigung nach unten gilt 120 m weit
    // nur ein Bruchteil der Verzögerung.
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

RacingLine build_racing_line(const Route& route, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                             Vec3 start, float from, float to, const LineSettings& settings) {
    Field field{collision, {}, {}};
    const int selector = route.reverse() ? 1 : 0;  // wie Race::find_zone
    for (const TrackZone& z : zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) && (z.selector == -1 || z.selector == selector))
            field.zones.push_back(&z);
    RacingLine line;
    const int stations = std::max(2, int((to - from) / kStation) + 1);
    const int half = int(kHalfWidth / kLateral);
    const int width = 2 * half + 1;
    constexpr int kShifts = 2 * kMaxShift + 1;
    std::vector<State> states(size_t(stations) * width * kShifts);
    std::vector<Vec3> place(size_t(stations) * width);  // Punkt je Kandidat (Boden wie beim günstigsten Anschluss)
    auto state = [&](int i, int j, int s) -> State& { return states[(size_t(i) * width + j) * kShifts + s]; };

    // Station 0: nur der Startpunkt (der Boden unter dem Auto).
    const RouteSample here = route.project(start);
    const int start_slot = std::clamp(half + int(std::lround(here.lateral / kLateral)), 0, width - 1);
    state(0, start_slot, kMaxShift).cost = 0.0f;
    place[size_t(start_slot)] = start;

    std::vector<float> best(width, FLT_MAX), next_best(width, FLT_MAX);  // günstigster Zustand je Kandidat
    best[size_t(start_slot)] = 0.0f;
    for (int i = 1; i < stations; ++i) {
        const float d = from + float(i) * kStation;
        std::fill(next_best.begin(), next_best.end(), FLT_MAX);
        bool any = false;
        for (int j = 0; j < width; ++j) {
            const float lateral = float(j - half) * kLateral;
            const Vec3 flat = route.smooth_at(d, lateral).point;
            int clear = -1;  // Wandabstand am Kandidaten, erst bei Bedarf geprüft
            float clear_z = 0;
            for (int m = 0; m < kShifts; ++m) {
                const int k = j - (m - kMaxShift);
                if (k < 0 || k >= width || best[size_t(k)] == FLT_MAX) continue;
                const Vec3 a = place[size_t(i - 1) * width + k];
                float z = 0;
                if (!field.ground(flat.x, flat.y, a.z, z)) continue;
                const Vec3 pos{flat.x, flat.y, z};
                if (clear < 0 || std::fabs(z - clear_z) > 0.5f)
                    clear = field.clear(pos, settings.clearance), clear_z = z;
                if (!clear || !field.open(a, pos)) continue;
                const float step = length_xy(pos - a) + 0.004f * std::fabs(lateral);
                State& target = state(i, j, m);
                for (int prev = 0; prev < kShifts; ++prev) {
                    const State& p = state(i - 1, k, prev);
                    if (p.cost == FLT_MAX) continue;
                    const float bend = float(m - prev);
                    const float cost = p.cost + step + kBendCost * bend * bend;
                    if (cost < target.cost) target = {cost, prev};
                }
                if (target.cost < next_best[size_t(j)]) {
                    next_best[size_t(j)] = target.cost;
                    place[size_t(i) * width + j] = pos;
                    any = true;
                }
            }
        }
        if (!any) {
            // Kein Anschluss: Stand mitnehmen (quer unverändert) und die Stelle melden.
            line.blocked.push_back(d);
            for (int j = 0; j < width; ++j) {
                if (best[size_t(j)] == FLT_MAX) continue;
                Vec3 pos = route.smooth_at(d, float(j - half) * kLateral).point;
                pos.z = place[size_t(i - 1) * width + j].z;
                field.ground(pos.x, pos.y, pos.z, pos.z);
                for (int prev = 0; prev < kShifts; ++prev) {
                    const State& p = state(i - 1, j, prev);
                    State& target = state(i, j, kMaxShift);
                    if (p.cost != FLT_MAX && p.cost + 1000.0f < target.cost) target = {p.cost + 1000.0f, prev};
                }
                next_best[size_t(j)] = state(i, j, kMaxShift).cost;
                place[size_t(i) * width + j] = pos;
            }
        }
        best.swap(next_best);
    }

    // Bestes Ende zurückverfolgen.
    int slot = 0, shift = 0;
    for (int j = 0; j < width; ++j)
        for (int s = 0; s < kShifts; ++s)
            if (state(stations - 1, j, s).cost < state(stations - 1, slot, shift).cost) slot = j, shift = s;
    line.points.resize(size_t(stations));
    for (int i = stations - 1; i >= 0; --i) {
        line.points[size_t(i)] = {place[size_t(i) * width + slot], from + float(i) * kStation, settings.max_speed};
        if (i == 0) break;
        const int previous = state(i, slot, shift).from;
        slot = std::clamp(slot - (shift - kMaxShift), 0, width - 1);
        shift = previous < 0 ? kMaxShift : previous;
    }

    // Glätten auf kleine Krümmung (nicht auf kurzen Weg): jeden Punkt dorthin ziehen, wo die zweiten Differenzen am
    // kleinsten sind, grob (weite Nachbarn) nach fein, solange Boden, Wandabstand und die Stücke zum Nachbarn passen.
    std::vector<LinePoint>& pts = line.points;
    const int n = int(pts.size());
    for (const int reach : {12, 8, 6, 4, 3, 2, 1}) {
        for (int pass = 0; pass < 200; ++pass) {
            for (int i = 1; i < n - 1; ++i) {
                auto at = [&](int k) { return pts[size_t(std::clamp(k, 0, n - 1))].pos; };
                const int r = std::min({reach, i, n - 1 - i});
                const Vec3 a = at(i - r), b = at(i + r), aa = at(i - 2 * r), bb = at(i + 2 * r);
                const Vec3 old = pts[size_t(i)].pos;
                const Vec3 move{(4.0f * (a.x + b.x) - aa.x - bb.x) / 6.0f - old.x,
                                (4.0f * (a.y + b.y) - aa.y - bb.y) / 6.0f - old.y, 0.0f};
                if (length_xy(move) < 0.05f) continue;
                Vec3 p{old.x + move.x * 0.5f, old.y + move.y * 0.5f, old.z};
                if (!field.ground(p.x, p.y, old.z, p.z)) continue;
                if (!field.clear(p, settings.clearance) || !field.open(pts[size_t(i - 1)].pos, p) ||
                    !field.open(p, pts[size_t(i + 1)].pos))
                    continue;
                pts[size_t(i)].pos = p;
            }
        }
    }

    set_line_speeds(line, settings);
    return line;
}

float resolve_wall_contacts(const TrackCollision& collision, Vehicle& v, std::vector<SphereContact>& scratch,
                            int& contacts) {
    float impact = 0;
    // Zwei Kugeln (vorn, hinten), ein Auto ist rund 4,4 m lang. Nur Flag-2-Wände; Flag-8-Flächen zeigen meist nach
    // unten (Unterseiten, module-collision.md) und würden das Auto in den Boden drücken.
    const Vec3 up = v.up() * 0.6f;
    for (const float along : {1.3f, -1.3f}) {
        const Vec3 center = v.position() + v.forward() * along + up;
        if (collision.sphere_contacts(center, 1.0f, polygon_kind::Wall, scratch) == 0) continue;
        // Nur den tiefsten Kontakt auflösen: an jeder Naht melden zwei Nachbarvierecke (module-collision.md).
        const SphereContact* deepest = &scratch[0];
        for (const SphereContact& c : scratch)
            if (c.depth > deepest->depth) deepest = &c;
        impact = (std::max)(impact, v.resolve_contact(deepest->normal, deepest->depth));
        ++contacts;
    }
    return impact;
}

LineDriver::LineDriver(RacingLine line, const TrackCollision& collision, const std::vector<TrackZone>& zones,
                       bool reverse, float finish)
    : line_(std::move(line)), collision_(collision), finish_(finish) {
    for (const TrackZone& z : zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) &&
            (z.selector == -1 || z.selector == (reverse ? 1 : 0)))
            zones_.push_back(z);
}

int LineDriver::nearest(Vec3 p, int from) const {
    const int n = int(line_.points.size());
    int best = std::max(0, from - 3);
    auto gap = [&](int i) {
        const Vec3 d = line_.points[size_t(i)].pos - p;
        return d.x * d.x + d.y * d.y;
    };
    for (int i = best + 1; i < std::min(n, from + 8); ++i)  // höchstens 40 m voraus: keine Abkürzung quer
        if (gap(i) < gap(best)) best = i;
    return best;
}

VehicleControls LineDriver::steer(const Vehicle& car, int index, float offset, float pace) const {
    const std::vector<LinePoint>& pts = line_.points;
    const int n = int(pts.size());
    const float speed = car.forward_speed();
    // Die Linie ist schon glatt: kurz vorausschauen, sonst schneidet das Auto Ecken in die Wand.
    const float lookahead = 6.0f + std::fabs(speed) * 0.25f;
    const int aim = std::clamp(index + std::max(1, int(std::lround(lookahead / kStation))), 1, n - 1);
    const Vec3 ahead = pts[size_t(aim)].pos - pts[size_t(aim - 1)].pos;
    const Vec3 left = normalize({-ahead.y, ahead.x, 0.0f});
    const Vec3 target = pts[size_t(aim)].pos + left * offset;
    const Vec3 fwd = normalize({car.forward().x, car.forward().y, 0.0f});
    const Vec3 to{target.x - car.position().x, target.y - car.position().y, 0.0f};

    VehicleControls c;
    c.steer = std::clamp(std::atan2(fwd.x * to.y - fwd.y * to.x, dot(fwd, to)) / 0.35f, -1.0f, 1.0f);
    // Erlaubtes Tempo kurz voraus (Reaktionszeit der Pedale).
    const int react = std::min(n - 1, index + int(std::fabs(speed) * 0.2f / kStation));
    const float allowed = pace * std::min(pts[size_t(index)].speed, pts[size_t(react)].speed);
    const float diff = std::max(8.0f, allowed) - speed;
    c.brake = diff < -1.0f ? std::clamp(-diff * 0.3f, 0.0f, 1.0f) : 0.0f;
    c.throttle = c.brake > 0 ? 0.0f : std::clamp(diff * 0.5f + 0.5f, 0.0f, 1.0f);
    // Nitro auf Geraden (die Physik zündet einmal je Druck).
    c.nitrous = pace >= 1.0f && car.nitrous_left() > 0 && !car.nitrous_on() && car.gear() >= 2 &&
                car.wheels_on_ground() == 4 && std::fabs(c.steer) < 0.15f && diff > 8.0f;
    return c;
}

void LineDriver::plan(const Vehicle& start) {
    constexpr float kDt = 1.0f / 60.0f;  // RaceSimulation::kStep
    constexpr int kHold = 12;            // 0,2 s je Entscheidung
    constexpr size_t kBeam = 24;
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
    std::vector<Ride> beam = {{start, 0, 0.0f, -1, 0.0f, 0}};
    std::vector<Ride> next;
    std::vector<SphereContact> scratch;
    const int n = int(line_.points.size());
    const float goal = finish_ - line_.points.front().distance + 15.0f;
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
                    r.index = nearest(r.car.position(), r.index);
                    r.car.step(steer(r.car, r.index, offset, pace), kDt);
                    int contacts = 0;
                    const float impact = resolve_wall_contacts(collision_, r.car, scratch, contacts);
                    r.penalty += 0.1f * float(contacts) + 0.5f * impact;
                    dead = r.car.velocity().z < -25.0f && r.car.wheels_on_ground() == 0;
                }
                const Vec3 p = r.car.position();
                for (const TrackZone& z : zones_)
                    dead = dead || ((z.z_limit == 0.0f || p.z < z.z_limit) && z.contains(p.x, p.y));
                if (dead) continue;
                r.index = nearest(p, r.index);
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
    Vehicle car = start;
    int index = 0;
    for (const int a : actions) {
        const float offset = kOffsets[a / kPaceCount], pace = kPaces[a % kPaceCount];
        for (int k = 0; k < kHold; ++k) {
            index = nearest(car.position(), index);
            const VehicleControls c = steer(car, index, offset, pace);
            car.step(c, kDt);
            int contacts = 0;
            resolve_wall_contacts(collision_, car, scratch, contacts);
            plan_.push_back(c);
        }
        index = nearest(car.position(), index);
    }
}

VehicleControls LineDriver::drive(const Vehicle& car) {
    if (plan_.empty() && at_ == 0) plan(car);
    if (at_ < plan_.size()) return plan_[at_++];
    VehicleControls stop;  // Fahrt zu Ende
    stop.brake = 1;
    return stop;
}

}  // namespace nfsu
