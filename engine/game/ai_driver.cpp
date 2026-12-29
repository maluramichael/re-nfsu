#include "game/ai_driver.h"

#include <algorithm>
#include <cmath>

#include "core/sim_math.h"

namespace nfsu {
namespace {

float clamp(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Kurswinkeldifferenz b - a in (-pi, pi].
float heading_delta(float a, float b) {
    const float pi = 3.14159265358979f;
    float d = std::fmod(b - a + pi, 2.0f * pi);
    if (d < 0) d += 2.0f * pi;
    return d - pi;
}

constexpr float kCurvatureWindow = 12.0f;  // m, über diese Länge wird die Richtungsänderung gemessen
constexpr float kSampleStep = 5.0f;        // m zwischen den Stichproben voraus
constexpr float kMaxHorizon = 220.0f;      // m
constexpr float kAvoidStep = 2.0f;         // m zwischen den Einträgen der Ausweichtabelle
constexpr float kAvoidMargin = 3.0f;       // m Abstand zu Rücksetzzonen (halbe Autobreite plus Spur)
constexpr int kAvoidMaxShift = 20;         // m größte seitliche Verschiebung (Routenknoten liegen bis 12 m in Zonen)
constexpr float kLineLane = 8.0f;          // m größter Abstand der eigenen Linie zur gemeinsamen (follow_line)
constexpr float kLaneSpread = 20.0f;       // m: so früh vor einer Enge rückt das Auto an die gemeinsame Linie heran
constexpr float kAvoidSpread = 24.0f;      // m: so früh vor und so lange nach einer Zone wird schon verschoben

constexpr float kFullLock = 0.7853982f;  // rad, 45 degrees: the most the wheels turn

// Ausweichen vor Hindernissen (eigene Werte).
constexpr float kEvadeSight = 40.0f;   // m, mindestens so weit voraus
constexpr float kEvadeSeconds = 2.5f;  // so lange vor der Begegnung wird ausgewichen
constexpr float kEvadeMargin = 0.6f;   // m Luft neben dem Hindernis
constexpr float kEvadeRate = 10.0f;    // m/s, so schnell wandert die Ziellage
constexpr float kEvadeProbe = 8.0f;    // m zwischen den Prüfpunkten der Ausweichlage
constexpr float kCreepSpeed = 3.0f;    // m/s: an stehenden Hindernissen vorbeischieben statt ewig zu warten

constexpr float kSlipCutAfter = 10.0f;  // s after the start (0x6cca94, 0x460100)

constexpr float kRolling = 1.0f;         // m/s: slower than this the heading counts as direction (0x6cc7bc)
constexpr float kSameLevel = 5.0f;       // m of height to a car on the same road
constexpr float kTrafficView = 50.0f;    // m, at least so far an opponent sees the traffic (0x700680)
constexpr float kTrafficSeconds = 3.0f;  // or so long until it is there (0x462390)
constexpr float kEvadeSteps[] = {0.0f, 2.5f, -2.5f, 4.0f, -4.0f, 6.0f, -6.0f, 8.0f, -8.0f};

}  // namespace

AiDriver::AiDriver(const Route& route, AiSettings settings, const TrackData* track)
    : route_(route), settings_(settings) {
    if (track) build_avoidance(*track);
}

// Ausweichtabelle: Wo die Linie (mit Spur) eine Rücksetzzone (Typ 2/3, 0x427ed0) streift, die kleinste seitliche
// Verschiebung, mit der sie samt Rand frei ist. Die Route schneidet an Kreuzungen oft Ecken solcher Zonen, die im
// Spiel hinter Absperrungen liegen; ohne Kollision würde die KI dort ständig zurückgesetzt.
void AiDriver::build_avoidance(const TrackData& track) {
    const int selector = route_.reverse() ? 1 : 0;  // wie Race::test_wrong_way (I)
    std::vector<const TrackZone*> zones;
    for (const TrackZone& z : track.zones)
        if ((z.type == ZoneReset || z.type == ZoneResetToTarget) && (z.selector == -1 || z.selector == selector)) {
            zones.push_back(&z);
            zones_.push_back(z);
        }
    if (zones.empty()) return;

    auto blocked = [&](const RouteSample& s) {
        const Vec3 side = lateral_axis(s.tangent) * kAvoidMargin;
        const Vec3 ahead = s.tangent * kAvoidMargin;
        const Vec3 probes[5] = {s.point, s.point + side, s.point - side, s.point + ahead, s.point - ahead};
        for (const TrackZone* z : zones)
            for (const Vec3& p : probes)
                if (z->contains(p.x, p.y)) return true;
        return false;
    };

    const size_t n = size_t(route_.length() / kAvoidStep) + 1;
    std::vector<float> raw(n, 0.0f);
    bool any = false;
    for (size_t i = 0; i < n; ++i) {
        const float d = float(i) * kAvoidStep;
        if (!blocked(route_.smooth_at(d, settings_.lane_offset))) continue;
        any = true;
        for (int k = 1; k <= kAvoidMaxShift; ++k) {
            if (!blocked(route_.smooth_at(d, settings_.lane_offset + float(k)))) {
                raw[i] = float(k);
                break;
            }
            if (!blocked(route_.smooth_at(d, settings_.lane_offset - float(k)))) {
                raw[i] = -float(k);
                break;
            }
        }
    }
    if (!any) return;
    // Früh hinüber und spät zurück: je Eintrag die betragsgrößte Verschiebung im Umkreis.
    const int spread = int(kAvoidSpread / kAvoidStep);
    avoid_.assign(n, 0.0f);
    for (int i = 0; i < int(n); ++i)
        for (int k = -spread; k <= spread; ++k) {
            int j = i + k;
            if (route_.closed())
                j = (j % int(n) + int(n)) % int(n);
            else if (j < 0 || j >= int(n))
                continue;
            if (std::fabs(raw[j]) > std::fabs(avoid_[i])) avoid_[i] = raw[j];
        }
}

// Eigene Regel (Karten 3514, 3522). Vorher suchte build_line je Fahrer gierig um die Route herum (höchstens 40 m) und
// nahm den obersten Boden. Das scheiterte auf drei Arten: Auf TRACKB1008 liegen beide Fahrbahnen bis 80 m neben der
// Route, die rechte führt in eine Sackgasse; auf 1003 rückwärts sprang die Linie bei 705 m von der unteren Straße
// (z 40) auf die Brücke darüber (z 52); auf 1006 lief sie bei 275 m mit einem Sprung von 13 m quer am Rand einer
// Rücksetzzone entlang. Die gemeinsame Linie (build_racing_line) sucht den ganzen Weg auf einmal in Anschlusshöhe.
void AiDriver::follow_line(const RacingLine& corridor, float start_distance, const GroundAt& free_at) {
    const std::vector<LinePoint>& pts = corridor.points;
    if (pts.size() < 2) return;
    const float length = route_.length();
    const float from = pts.front().distance;
    const float span = pts.back().distance - from;
    // Punkt der gemeinsamen Linie bei einer Strecke (linear zwischen den Stationen).
    auto corridor_at = [&](float d) {
        float e = d - from;
        if (route_.closed()) e = std::fmod(std::fmod(e, length) + length, length);
        const float k = std::clamp(e / span * float(pts.size() - 1), 0.0f, float(pts.size() - 1));
        const size_t a = std::min(size_t(k), pts.size() - 2);
        const float t = k - float(a);
        return pts[a].pos + (pts[a + 1].pos - pts[a].pos) * t;
    };
    // Querlage zur geglätteten Route.
    auto lateral_of = [&](float d, Vec3 p) {
        const RouteSample s = route_.smooth_at(d);
        return dot(Vec3{p.x - s.point.x, p.y - s.point.y, 0.0f}, lateral_axis(s.tangent));
    };
    // Wo die gemeinsame Linie die Querachse der Route bei d schneidet (Querlage und Höhe). Die Stationen tragen die
    // Strecke, an der sie gesetzt wurden, das Glätten schiebt sie aber auch entlang: Auf TRACKB1008 rückwärts lag der
    // Stationspunkt am Start 23 m vor der Stelle, die seine Strecke nennt, die Querlage aus ihm traf eine Stelle ohne
    // Boden. Gesucht wird nahe der Station mit dieser Strecke; ohne Schnitt gilt der Stationspunkt.
    auto cross_at = [&](float d, float& lateral, float& z) {
        const RouteSample s = route_.smooth_at(d);
        const Vec3 axis = lateral_axis(s.tangent);
        const Vec3 guess = corridor_at(d);
        lateral = lateral_of(d, guess);
        z = guess.z;
        float e = d - from;
        if (route_.closed()) e = std::fmod(std::fmod(e, length) + length, length);
        const int n = int(pts.size());
        const int k0 = int(e / span * float(n - 1));
        float best = 1e9f;
        for (int k = k0 - 12; k <= k0 + 12; ++k) {
            int a = k, b = k + 1;
            if (route_.closed()) {
                a = (a % n + n) % n;
                b = (b % n + n) % n;
            } else if (a < 0 || b >= n) {
                continue;
            }
            const Vec3 pa = pts[size_t(a)].pos, pb = pts[size_t(b)].pos;
            const Vec3 ab{pb.x - pa.x, pb.y - pa.y, 0.0f};
            const float den = axis.x * ab.y - axis.y * ab.x;  // Schnitt S + axis t = pa + ab u
            if (std::fabs(den) < 1e-6f) continue;
            const Vec3 w{pa.x - s.point.x, pa.y - s.point.y, 0.0f};
            const float t = (w.x * ab.y - w.y * ab.x) / den;
            const float u = (w.x * axis.y - w.y * axis.x) / den;
            if (u < 0.0f || u > 1.0f) continue;
            const Vec3 hit = s.point + axis * t;
            const float off = sim::hypot(hit.x - guess.x, hit.y - guess.y);
            if (off < best) best = off, lateral = t, z = pa.z + (pb.z - pa.z) * u;
        }
    };
    auto in_zone = [&](Vec3 p) {
        for (const TrackZone& z : zones_) {
            if (z.z_limit != 0.0f && p.z >= z.z_limit) continue;  // 0x427ed0: nur unterhalb der Grenze
            for (const Vec3 o : {Vec3{0, 0, 0}, Vec3{kAvoidMargin, 0, 0}, Vec3{-kAvoidMargin, 0, 0},
                                 Vec3{0, kAvoidMargin, 0}, Vec3{0, -kAvoidMargin, 0}})
                if (z.contains(p.x + o.x, p.y + o.y)) return true;
        }
        return false;
    };

    // Abstand zur gemeinsamen Linie am Startplatz, höchstens 8 m.
    float start_lateral = 0, start_z = 0;
    cross_at(start_distance, start_lateral, start_z);
    const float lane = std::clamp(settings_.lane_offset - start_lateral, -kLineLane, kLineLane);
    const size_t n = size_t(length / kAvoidStep) + 1;
    std::vector<float> base(n), base_z(n), share(n, 0.0f);
    for (size_t i = 0; i < n; ++i) {
        const float d = float(i) * kAvoidStep;
        cross_at(d, base[i], base_z[i]);
        // Größter Anteil des eigenen Abstands, bei dem Boden in der Höhe der Linie und Platz ist.
        for (const float f : {1.0f, 0.5f}) {
            Vec3 p = route_.smooth_at(d, base[i] + f * lane).point;
            float z = 0;
            if (!free_at(p, base_z[i], z)) continue;
            p.z = z;
            if (in_zone(p)) continue;
            share[i] = f;
            break;
        }
    }
    // Früh hinüber und spät zurück: je Eintrag der kleinste Anteil im Umkreis, dann über denselben Umkreis gemittelt.
    // Das Mittel bleibt unter dem erlaubten Anteil (jeder Wert im Umkreis ist schon ein Minimum über diesen Eintrag)
    // und macht aus dem Sprung einen Übergang über 40 m.
    const int spread = int(kLaneSpread / kAvoidStep);
    auto neighbour = [&](int i, int k) {
        int j = i + k;
        return route_.closed() ? (j % int(n) + int(n)) % int(n) : std::clamp(j, 0, int(n) - 1);
    };
    std::vector<float> narrow(n);
    for (int i = 0; i < int(n); ++i) {
        float f = share[size_t(i)];
        for (int k = -spread; k <= spread && f > 0; ++k) f = std::min(f, share[size_t(neighbour(i, k))]);
        narrow[size_t(i)] = f;
    }
    avoid_.assign(n, 0.0f);
    height_.assign(n, 0.0f);
    grounded_.assign(n, 0);
    for (int i = 0; i < int(n); ++i) {
        float f = 0;
        for (int k = -spread; k <= spread; ++k) f += narrow[size_t(neighbour(i, k))];
        f /= float(2 * spread + 1);
        const float d = float(i) * kAvoidStep;
        const float lateral = base[size_t(i)] + f * lane;
        avoid_[size_t(i)] = lateral - settings_.lane_offset;
        float z = base_z[size_t(i)];
        // Ohne Boden (Sprung über eine Lücke, dort führt die gemeinsame Linie gerade weiter): kein Ort zum
        // Zurücksetzen.
        grounded_[size_t(i)] = free_at(route_.smooth_at(d, lateral).point, base_z[size_t(i)], z) ? 1 : 0;
        height_[size_t(i)] = z;
    }
    line_built_ = true;
}

int AiDriver::entry(float distance) const {
    const int n = int(avoid_.size());
    const int i = int(std::floor(distance / kAvoidStep + 0.5f));
    return route_.closed() ? (i % n + n) % n : (i < 0 ? 0 : (i >= n ? n - 1 : i));
}

float AiDriver::avoid_offset(float distance) const {
    if (avoid_.empty()) return 0.0f;
    if (!line_built_) return avoid_[size_t(entry(distance))];
    // Linie: zwischen den Einträgen linear, sie ist schon stetig.
    const float x = distance / kAvoidStep;
    const float t = x - std::floor(x);
    const float a = avoid_[size_t(entry(std::floor(x) * kAvoidStep))];
    const float b = avoid_[size_t(entry((std::floor(x) + 1.0f) * kAvoidStep))];
    return a + (b - a) * t;
}

Vec3 AiDriver::line_point(float distance) const {
    return route_.smooth_at(distance, settings_.lane_offset + avoid_offset(distance)).point;
}

void AiDriver::line_pose(float distance, Vec3& position, float& heading) const {
    if (!route_.closed()) distance = std::clamp(distance, 0.0f, route_.length());
    // Nächster Eintrag mit Boden und Platz voraus, höchstens 200 m (Sprünge sind kürzer).
    for (int k = 0; k < 100 && !grounded_.empty() && !grounded_[size_t(entry(distance))]; ++k) {
        if (!route_.closed() && distance + kAvoidStep > route_.length()) break;
        distance += kAvoidStep;
    }
    position = line_point(distance);
    position.z = height_.empty() ? 0.0f : height_[size_t(entry(distance))];
    const Vec3 d = line_point(distance + kAvoidStep) - line_point(distance - kAvoidStep);
    heading = sim::atan2(d.y, d.x);
}

void AiDriver::notify_reset() {
    cursor_.reset();
    stuck_for_ = 0;
    recover_left_ = 0;
    lost_ = false;
    lost_for_ = 0;
    evade_ = 0;
    evade_goal_ = 0;
    if (pace_) pace_->pedals().release();
    if (path_) path_->clear();
    if (actions_) actions_->reset();
    if (steering_) steering_->release();
}

AiDriver::Obstruction AiDriver::obstruction(const VehicleState& car, const RouteSample& here, float speed,
                                            float extra) const {
    const float sight = std::max(kEvadeSight, speed * kEvadeSeconds);
    Obstruction out;
    for (const RoadObstacle& o : *obstacles_) {
        if (std::fabs(o.height - car.position.z) > 5.0f) continue;
        const float distance = route_.wrap_distance(o.distance, here.distance);
        const float length = o.half_length + settings_.half_length;
        const float closing = speed - o.speed;
        if (distance < -length || distance > std::max(sight, closing * kEvadeSeconds)) continue;
        if (distance > length + 4.0f && closing <= 0.5f) continue;  // fährt vorneweg
        // Querlage bei der Begegnung (Querverkehr und Spurwechsel).
        const float until = closing > 1.0f ? std::min(3.0f, std::max(0.0f, distance - length) / closing) : 0.0f;
        const float there = o.lateral + o.lateral_speed * until;
        const float mine = line_lateral(o.distance) + extra;
        const float room = o.half_width + settings_.half_width + kEvadeMargin;
        const bool in_line = std::fabs(there - mine) < room;
        // Kurz davor zählt auch, wo das Auto wirklich ist.
        const bool under_nose = distance < speed * 0.6f + length && std::fabs(there - here.lateral) < room &&
                                std::fabs(mine - there) < std::fabs(mine - here.lateral);
        if (!in_line && !under_nose) continue;
        if (distance - length < out.gap) out = {distance - length, o.speed, true};
    }
    return out;
}

bool AiDriver::open_road(const VehicleState& car, const RouteSample& here, float extra, float reach) const {
    if (!drivable_ || extra == 0.0f) return true;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
    for (float x = kEvadeProbe; x <= reach; x += kEvadeProbe) {
        const float d = here.distance + x;
        Vec3 p = route_.smooth_at(d, line_lateral(d) + extra).point;
        p.z = car.position.z;
        if (!drivable_(p)) return false;
    }
    return true;
}

std::optional<float> AiDriver::beside_line(Vec3 position) const {
    if (!path_ || !path_->valid()) return std::nullopt;
    return path_->beside_line(position).lateral;
}

// The other cars as the actions of the original see them.
std::vector<Neighbour> AiDriver::neighbours(const RouteSample& here, float speed) const {
    std::vector<Neighbour> out;
    if (!rivals_ || !path_) return out;
    const float height = (*rivals_)[self_].position.z;
    const std::vector<size_t>& touches = (*rivals_)[self_].touches;
    for (size_t i = 0; i < rivals_->size(); ++i) {
        const RoadRacer& r = (*rivals_)[i];
        if (i == self_ || !r.in_race) continue;
        Neighbour n;
        n.id = i;
        n.gap = route_.wrap_distance(r.distance, here.distance);
        n.speed = r.along;
        n.accel = r.accel;
        n.place = path_->beside_line(r.position);
        n.half_width = r.half_width;
        n.half_length = r.half_length;
        n.human = r.human;
        if (r.backing) {  // its way goes straight on along its movement (0x456ce0)
            n.backing = true;
            n.side_speed = r.across;
            n.accel = 0;
        }
        n.other_level = std::fabs(r.position.z - height) > kSameLevel;
        n.touches = std::find(touches.begin(), touches.end(), i) != touches.end();
        out.push_back(n);
    }
    add_traffic(out, here, speed);
    return out;
}

void AiDriver::add_traffic(std::vector<Neighbour>& out, const RouteSample& here, float speed) const {
    if (!obstacles_ || !path_) return;
    const float height = (*rivals_)[self_].position.z;
    const float reach = std::max(kTrafficView, kTrafficSeconds * speed);
    for (const RoadObstacle& o : *obstacles_) {
        const float gap = route_.wrap_distance(o.distance, here.distance);
        if (std::fabs(o.height - height) > kSameLevel || gap < -kTrafficView || gap > reach) continue;
        Neighbour n;
        n.id = rivals_->size() + o.id;
        n.gap = gap;
        n.speed = o.speed;
        n.side_speed = o.lateral_speed;
        n.place = path_->beside_line(o.position);
        n.half_width = o.half_width;
        n.half_length = o.half_length;
        n.traffic = true;
        if (o.side_street_end) n.side_street_end = route_.wrap_distance(*o.side_street_end, here.distance);
        out.push_back(n);
    }
}

Facing AiDriver::facing(const VehicleState& car, const OpponentPath& path) {
    const auto flat = [](Vec3 v) { return normalize({v.x, v.y, 0.0f}); };
    const Vec3 heading = flat(car.forward), road = flat(path.road_direction());
    const Vec3 moving = car.speed() < kRolling ? heading : flat(car.velocity);
    Facing f;
    f.target = dot(moving, flat(path.ahead(car.position, opponent_look_ahead(car.speed())) - car.position));
    f.line = dot(heading, flat(path.line_ahead() - car.position));
    f.road = dot(heading, road);
    f.across = dot(heading, lateral_axis(road));
    return f;
}

OpponentBody AiDriver::own_body(const VehicleState& car, const OpponentPath& path, float speed) const {
    const RoadRacer& me = (*rivals_)[self_];
    const RoadBeside place = path.beside_line(car.position);
    OpponentBody own;
    own.speed = speed;
    own.accel = me.accel;
    own.lateral = place.lateral;
    own.half_width = me.half_width;
    own.half_length = me.half_length;
    own.side_speed = me.across;
    own.braking = me.braking;
    own.wheels_on_ground = me.wheels_on_ground;
    own.upright = me.upright;
    own.forward_speed = car.forward_speed();
    own.along = me.along;
    own.outside = place.outside();
    own.front_touch = me.front_touch;
    own.rear_touch = me.rear_touch;
    own.facing = facing(car, path);
    return own;
}

float AiDriver::act(const VehicleState& car, const RouteSample& here, float speed, float dt) {
    if (!actions_ || !path_) return OpponentActions::kNoLimit;
    const std::vector<Neighbour> others = neighbours(here, speed);
    const std::vector<PathNode> nodes = path_->nodes(car.position);
    const bool backed_out = unstucks();
    const OpponentActions::Order order =
        actions_->update({race_clock_, dt, own_body(car, *path_, speed), others, nodes});
    if (backed_out && !unstucks()) {  // 0x452190
        if (steering_) steering_->release();
        if (pace_) pace_->pedals().release();
    }
    if (!order.offsets.empty()) path_->set_offsets(order.offsets);
    wants_nitrous_ = order.nitrous;
    ordered_speed_ = order.speed;
    return order.speed_limit;
}

float AiDriver::choose_lane(const VehicleState& car, const RouteSample& here, float speed, float dt) {
    wants_nitrous_ = false;
    ordered_speed_.reset();
    if (!acts()) return obstacles_ ? avoid_obstacles(car, here, speed, dt) : settings_.max_speed;
    evade_goal_ = 0;
    evade_ += std::clamp(-evade_, -kEvadeRate * dt, kEvadeRate * dt);
    return std::min(settings_.max_speed, act(car, here, speed, dt));
}

// Eigene Regel: Hindernisse, denen sich das Auto nähert und die seine Linie schneiden. Die erste seitliche Lage ohne
// solches Hindernis und mit freier Straße wird angefahren; gibt es keine, bremst es auf die Strecke davor.
float AiDriver::avoid_obstacles(const VehicleState& car, const RouteSample& here, float speed, float dt) {
    float cap = settings_.max_speed;
    const Obstruction straight = obstruction(car, here, speed, 0.0f);
    if (!straight.found) {
        // Zurück auf die Linie, sobald sie frei ist.
        evade_goal_ = 0;
    } else if (obstruction(car, here, speed, evade_goal_).found) {
        const float reach = std::clamp(straight.gap + 12.0f, 16.0f, 48.0f);
        bool found = false;
        float best = 0;
        for (const float extra : kEvadeSteps) {
            if (extra == 0.0f || obstruction(car, here, speed, extra).found || !open_road(car, here, extra, reach))
                continue;
            // Möglichst nahe an der jetzigen Lage.
            if (!found || std::fabs(extra - evade_) < std::fabs(best - evade_)) best = extra, found = true;
        }
        if (found) evade_goal_ = best;
    }

    const Obstruction ahead = obstruction(car, here, speed, evade_goal_);
    if (ahead.found) {
        const float room = std::max(0.0f, ahead.gap - 3.0f) * (ahead.speed < 0 ? 0.5f : 1.0f);
        const float other = std::max(0.0f, ahead.speed);
        cap = std::sqrt(other * other + 2.0f * 0.7f * settings_.brake_decel * room);
        if (std::fabs(ahead.speed) < 1.0f) cap = std::max(cap, kCreepSpeed);
    }
    const float step = kEvadeRate * dt;
    evade_ += std::clamp(evade_goal_ - evade_, -step, step);
    return cap;
}

// Höchste Geschwindigkeit, mit der man jetzt fahren darf, um alle Kurven bis zum Bremshorizont zu schaffen.
float AiDriver::corner_speed(float distance, float speed) const {
    const float horizon = std::min(kMaxHorizon, speed * speed / (2.0f * settings_.brake_decel) + 30.0f);
    float allowed = settings_.max_speed;
    // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
    for (float x = 0; x <= horizon; x += kSampleStep) {
        const float d = distance + x;
        float turn = 0, arc = kCurvatureWindow;
        if (line_built_) {
            // Krümmung der eigenen Linie: Sie liegt auf TRACKB1008 bis 80 m neben der Route und biegt dort anders.
            const Vec3 p0 = line_point(d - kCurvatureWindow), p1 = line_point(d), p2 = line_point(d + kCurvatureWindow);
            const Vec3 in = p1 - p0, out = p2 - p1;
            arc = 0.5f * (std::sqrt(dot(in, in)) + std::sqrt(dot(out, out)));
            turn = std::fabs(sim::atan2(in.x * out.y - in.y * out.x, in.x * out.x + in.y * out.y));
            if (arc < 1.0f) continue;
        } else {
            const RouteSample a = route_.smooth_at(d - kCurvatureWindow * 0.5f);
            const RouteSample b = route_.smooth_at(d + kCurvatureWindow * 0.5f);
            turn = std::fabs(heading_delta(sim::atan2(a.tangent.y, a.tangent.x), sim::atan2(b.tangent.y, b.tangent.x)));
        }
        const float curvature = turn / arc;
        const float v_corner = curvature > 1e-4f ? std::sqrt(settings_.lateral_accel / curvature) : settings_.max_speed;
        allowed = std::min(allowed, std::sqrt(v_corner * v_corner + 2.0f * settings_.brake_decel * x));
    }
    return allowed;
}

void AiDriver::press_pedals(DriveControls& c, const VehicleState& car, OpponentPace& pace, float dt) {
    const float speed = car.forward_speed();
    const DriveDirection::Phase phase = direction_.update(target_speed_, speed);
    rolls_back_ = phase.mirror_steering;
    if (phase.brake) {
        pace.pedals().release();
        c.reverse_gear = speed < 0;
        c.brake = DriveDirection::kBrake;
        return;
    }
    const float sign = phase.reverse_gear ? -1.0f : 1.0f;
    const float pedal = pace.pedals().update(
        {sign * target_speed_, sign * speed, slip_for_pedals(car.wheel_slip, speed), race_clock_ > kSlipCutAfter}, dt);
    c.reverse_gear = phase.reverse_gear;
    c.throttle = std::max(0.0f, pedal);
    c.brake = std::max(0.0f, -pedal);
}

void AiDriver::set_pedals(DriveControls& c, const VehicleState& car, float dt, bool race_running) {
    const float speed = car.forward_speed();
    if (!race_running) {
        c.brake = 1.0f;
        if (pace_) pace_->pedals().release();
        return;
    }
    if (pace_) {
        press_pedals(c, car, *pace_, dt);
        return;
    }
    const float diff = target_speed_ - speed;
    c.throttle = clamp(diff * 0.5f, 0.0f, 1.0f);
    c.brake = diff < -0.5f ? clamp(-diff * 0.3f, 0.0f, 1.0f) : 0.0f;
}

float AiDriver::line_lateral(float distance) const {
    if (path_ && path_->valid()) return path_->lateral_at(distance);
    return settings_.lane_offset + avoid_offset(distance);
}

// Verloren: weit neben der Route und neben der eigenen Linie (Spur plus Ausweichen), und das eine Weile lang.
// Nur die eigene Linie zu messen, würde direkt nach einem Reset auf einen Routenknoten in einer
// Ausweichstrecke sofort wieder auslösen.
void AiDriver::update_lost(const RouteSample& here, float dt) {
    const float from_line = std::fabs(here.lateral - line_lateral(here.distance) - evade_);
    if (std::min(from_line, here.off_route) > settings_.lost_distance)
        lost_for_ += dt;
    else
        lost_for_ = 0;
    lost_ = lost_for_ >= settings_.lost_time;
}

void AiDriver::steer_on_roads(DriveControls& c, const VehicleState& car, const RouteSample& here, float dt) {
    if (!path_ || !steering_) return;
    const float reach = opponent_look_ahead(car.forward_speed());
    target_ = path_->ahead(car.position, reach) + lateral_axis(here.tangent) * evade_;
    const float angle = steering_->update(car, target_, rolls_back_ ? -1.0f : 1.0f, dt);
    c.wheel_angle = angle;
    c.steer = clamp(angle / kFullLock, -1.0f, 1.0f);
}

void AiDriver::steer_on_own_line(DriveControls& c, const VehicleState& car, const RouteSample& here) {
    // Lenken: Vorausschaupunkt auf der eigenen Spur.
    const float speed = car.forward_speed();
    const float lookahead = settings_.lookahead_min + std::fabs(speed) * settings_.lookahead_time;
    // Ausweichen gilt für die ganze Strecke bis zum Zielpunkt, sonst schneidet das Auto die Zonenecke auf dem Weg
    // dorthin.
    const float aim = here.distance + lookahead;
    float shift = 0;
    if (line_built_) {
        shift = avoid_offset(aim);  // fahrbare Linie (build_line) ist schon stetig
    } else {
        // NOLINTNEXTLINE(clang-analyzer-security.FloatLoopCounter): Abtastweite, die Rundung spielt keine Rolle
        for (float x = here.distance; x <= aim; x += kAvoidStep) {
            const float o = avoid_offset(x);
            if (std::fabs(o) > std::fabs(shift)) shift = o;
        }
    }
    target_ = visible_target(car, here.distance, settings_.lane_offset + shift + evade_, lookahead);
    const Vec3 fwd = normalize({car.forward.x, car.forward.y, 0.0f});
    const Vec3 to = {target_.x - car.position.x, target_.y - car.position.y, 0.0f};
    const float error = sim::atan2(fwd.x * to.y - fwd.y * to.x, dot(fwd, to));  // > 0: Ziel gegen den Uhrzeigersinn
    c.steer = clamp(error / settings_.full_steer_angle, -1.0f, 1.0f);
    // Eigene Regel (Karte 3514): Reicht der volle Einschlag nicht, vom Gas. Die Fahrphysik gibt mit Gas weniger
    // Lenkwinkel frei (0x460a80, Pedalanteil in Vehicle::steering); mit Vollgas bei vollem Einschlag schob das
    // Spielerauto (RX7) auf allen Strecken über die Linie hinaus und kam auf 48 der 73 Rücksetzungen (FPU 53 Bit).
    if (line_built_ && std::fabs(error) > settings_.full_steer_angle && speed > 10.0f) c.throttle = 0.0f;
}

// Festgefahren: kaum Fahrt trotz Gas. Dann kurz rückwärts mit Gegenlenkung (ai_stuck.md: Rückwärts, keine
// Rücksetzung).
void AiDriver::back_out(DriveControls& c, float speed, float dt, bool race_running) {
    cooldown_left_ = std::max(0.0f, cooldown_left_ - dt);
    if (recover_left_ > 0) {
        recover_left_ -= dt;
        c = {};
        c.reverse = true;
        c.throttle = 0.6f;
        c.steer = recover_steer_;
        if (pace_) pace_->pedals().release();
        if (steering_) steering_->release();
        return;
    }
    if (race_running && std::fabs(speed) < settings_.stuck_speed && c.throttle > 0.5f)
        stuck_for_ += dt;
    else
        stuck_for_ = 0;
    if (stuck_for_ > settings_.stuck_time && cooldown_left_ <= 0) {
        recover_left_ = settings_.recover_time;
        cooldown_left_ = settings_.recover_cooldown;
        recover_steer_ = -c.steer;  // rückwärts dreht dieselbe Lenkung den Kurs andersherum
        stuck_for_ = 0;
    }
}

DriveControls AiDriver::update(const VehicleState& car, float dt, bool race_running) {
    const RouteSample here = cursor_.update(route_, car.position);
    if (race_running) race_clock_ += dt;
    if (path_ && unstucks()) path_->clear();  // it looks for a new way in every frame (0x452070)
    if (path_ && race_running) path_->update({car.position, car.velocity, race_clock_});
    update_lost(here, dt);
    const float speed = car.forward_speed();
    float cap = settings_.max_speed;
    if (race_running && (obstacles_ || actions_)) cap = choose_lane(car, here, std::max(0.0f, speed), dt);

    target_speed_ = 0.0f;
    if (race_running) {
        const float road = pace_ ? pace_->target_speed(car.position, here.distance, dt)
                                 : corner_speed(here.distance, std::fabs(speed));
        target_speed_ = std::min(cap, ordered_speed_.value_or(road));
    }
    DriveControls c;
    set_pedals(c, car, dt, race_running);
    if (on_roads())
        steer_on_roads(c, car, here, dt);
    else
        steer_on_own_line(c, car, here);
    if (!acts()) back_out(c, speed, dt, race_running);
    return c;
}

Vec3 AiDriver::visible_target(const VehicleState& car, float distance, float lateral, float lookahead) const {
    const Vec3 full = route_.smooth_at(distance + lookahead, lateral).point;
    if (!visible_) return full;
    // Die Route ist eben (z = 0): geprüft wird in Höhe des Autos, mit eigener Linie in deren Höhe.
    auto at_car_height = [&](Vec3 p, float d) {
        return Vec3{p.x, p.y, line_built_ ? height_[size_t(entry(d))] : car.position.z};
    };
    if (visible_(car.position, at_car_height(full, distance + lookahead))) return full;
    for (const float f : {0.7f, 0.45f, 0.25f}) {
        const Vec3 p = route_.smooth_at(distance + lookahead * f, lateral).point;
        if (visible_(car.position, at_car_height(p, distance + lookahead * f))) return p;
    }
    // Die eigene Linie ist frei von Wänden; seitlich daneben zu zielen führte an Brücken auf die falsche Ebene
    // (TRACKB1106 bei (958, 349): Auto auf der Brücke, die Linie darunter). Dann lieber nah auf der Linie bleiben.
    if (line_built_) return route_.smooth_at(distance + lookahead * 0.25f, lateral).point;
    auto at_car_height_flat = [&](Vec3 p) { return Vec3{p.x, p.y, car.position.z}; };
    for (const float side : {3.0f, -3.0f, 6.0f, -6.0f, 9.0f, -9.0f, 12.0f, -12.0f}) {
        for (const float f : {1.0f, 0.5f}) {
            const Vec3 p = route_.smooth_at(distance + lookahead * f, lateral + side).point;
            if (visible_(car.position, at_car_height_flat(p))) return p;
        }
    }
    return full;
}

KinematicCar::KinematicCar(Vec3 position, float heading, Params params)
    : p_(params), pos_(position), heading_(heading) {}

void KinematicCar::place(Vec3 position, float heading) {
    pos_ = position;
    heading_ = heading;
    speed_ = 0;
}

void KinematicCar::step(const DriveControls& c, float dt) {
    const float drive = c.reverse ? -c.throttle * p_.reverse_accel : c.throttle * p_.accel;
    speed_ += drive * dt;
    // Bremse, Luftwiderstand und Rollwiderstand wirken gegen die Fahrt und kehren sie nie um.
    const float resist = c.brake * p_.brake + p_.drag * speed_ * speed_ + p_.roll;
    const float slow = resist * dt;
    if (std::fabs(speed_) <= slow)
        speed_ = 0;
    else
        speed_ -= std::copysign(slow, speed_);

    heading_ += speed_ / p_.wheelbase * sim::tan(clamp(c.steer, -1.0f, 1.0f) * p_.max_wheel_angle) * dt;
    pos_.x += sim::cos(heading_) * speed_ * dt;
    pos_.y += sim::sin(heading_) * speed_ * dt;
}

VehicleState KinematicCar::state() const {
    VehicleState s;
    s.position = pos_;
    s.forward = {sim::cos(heading_), sim::sin(heading_), 0.0f};
    s.velocity = s.forward * speed_;
    return s;
}

}  // namespace nfsu
