#include "game/drag_race.h"

#include <algorithm>
#include <cmath>

#include "core/sim_math.h"
#include "physics/drag_shift.h"

namespace nfsu {
namespace {

// Aus Speed.exe.
constexpr float kLaneKeyMinSpeed = 2.0f;                // 0x70031c: Spurwahl erst ab diesem Tempo
constexpr float kCrashImpulse = 35.0f;                  // 0x6b72c8: Totalschaden
constexpr float kTotaledHeat = 1.5f;                    // 0x465d00
constexpr float kAiHeatLift = 0.7f;                     // 0x45ffb0: Gegner gehen vom Gas
constexpr float kHumanWindow[3] = {3.0f, 1.5f, 1.0f};   // 0x6b70e0: Fensterfaktor des Menschen je Schwierigkeit
constexpr float kAiClutch[3] = {0.4f, 0.8f, 1.0f};      // 0x6b70ec: Kupplungsfaktor der Gegner
constexpr float kAiThrottle[3] = {0.93f, 0.97f, 1.0f};  // 0x6b7c20: Gasgrenze der Gegner

// Eigene Werte (Spurfolger und Ausweichen, im Spiel fährt die Aktions-KI auf dem Straßennetz).
constexpr float kLookPerSpeed = 0.6f, kLookMin = 8.0f, kLookMax = 45.0f;
constexpr float kFullSteerAngle = 0.25f;  // rad Kursfehler für vollen Einschlag
constexpr float kYawDamping = 0.8f;       // Einschlag je rad/s Gierrate
constexpr float kSteerQuiet = 0.03f, kSteerBase = 0.2f;
constexpr float kKeyThreshold = 0.5f;  // Lenkeingabe, ab der sie als Spurtaste gilt
constexpr float kLaneHalf = 1.8f;      // m: gleiche Spur
constexpr float kPassGap = 12.0f, kPassSeconds = 0.8f;
constexpr float kDecideEvery = 0.1f;                      // s zwischen zwei Spurentscheidungen
constexpr float kSightMin = 80.0f, kSightSeconds = 3.5f;  // Sichtweite voraus
constexpr float kTransitionMin = 20.0f;                   // m, kürzester Spurwechsel
constexpr float kProbeStep = 6.0f, kHalfWidth = 1.0f;
constexpr float kKeepSeconds = 2.5f;  // so lange freie Fahrt: kein Wechsel
constexpr float kChangeCost = 5.0f;   // m Sicht je m Querweg
constexpr float kKeepBonus = 5.0f;
constexpr float kBrakeSeconds = 1.2f;    // ohne so viel freie Fahrt wird gebremst
constexpr float kTopGearMargin = 50.0f;  // U/min unter der Redline im höchsten Gang
constexpr float kAfterChange = 40.0f;    // m hinter dem Ende eines Wechsels, die noch geprüft werden
constexpr float kLaunchSpeed = 8.0f;     // m/s, darunter Vollgas

float sight(float speed) {
    return (std::max)(kSightMin, speed * kSightSeconds);
}
// Weg eines Spurwechsels: bei hohem Tempo zieht das Auto nur träge quer.
float transition_length(float speed, float across) {
    return (std::max)(kTransitionMin, speed * (0.5f + 0.18f * std::fabs(across)));
}

float wrap_angle(float a) {
    while (a > 3.14159265f) a -= 6.28318531f;
    while (a < -3.14159265f) a += 6.28318531f;
    return a;
}

float next_unit(uint32_t& state) {  // Xorshift, nur für Startplätze und Streuung
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return float(state % 10000u) / 10000.0f;
}

}  // namespace

DragRace::DragRace(const ChunkFile& trackb, const Route& route, const TrackCollision& walls,
                   const RacerAiTuning& tuning, const DragSettings& settings)
    : route_(route),
      walls_(walls),
      lanes_(trackb, route),
      tuning_(tuning),
      settings_(settings),
      rng_(settings.seed * 2654435761u | 1u) {
    settings_.difficulty = std::clamp(settings_.difficulty, 0, 2);
}

std::vector<int> DragRace::grid_slots(int racers, bool career, uint32_t seed) {
    std::vector<int> slots(static_cast<size_t>((std::max)(racers, 1)));
    slots[0] = 3;
    for (size_t k = 1; k < slots.size(); ++k) slots[k] = int(k) - 1;
    if (career) {
        for (size_t k = 1; k < slots.size(); ++k)
            if (slots[k] == 0) std::swap(slots[0], slots[k]);
        if (slots.size() == 1) slots[0] = 0;
        return slots;
    }
    uint32_t state = seed * 2654435761u | 1u;
    next_unit(state);
    const size_t other = (std::min)(size_t(next_unit(state) * float(slots.size())), slots.size() - 1);
    std::swap(slots[0], slots[other]);
    return slots;
}

void DragRace::add(Vehicle& v, bool ai, int skill) {
    DragCar c;
    c.ai = ai;
    c.skill = std::clamp(skill, 0, 9);
    c.lane = route_.project(v.position()).lateral;
    c.last_gear = v.gear();
    const int d = settings_.difficulty;
    if (!ai) {
        v.set_drag_factors(settings_.career ? 1.0f : kHumanWindow[d], 1.0f);
    } else {
        v.set_drag_factors(1.0f, settings_.career ? 1.0f : kAiClutch[d]);
        // RacerAITuning, Satz je Können (0x476e02): +0x24/+0x28 Rückschalten, +0x2c/+0x30 Hochschalten. Können 0 wird
        // nicht übernommen.
        const float* row = &tuning_.v[224 + size_t(c.skill) * 21];
        if (c.skill > 0) v.set_shift_offsets(row[11], row[12], row[9], row[10]);
        // Eigene Regel: an der Linie halten die Gegner die Anfahrdrehzahl, gestreut wie ihre Schaltpunkte.
        c.launch_rpm = row[11] + next_unit(rng_) * (row[12] - row[11]);
    }
    cars_.push_back(c);
    vehicles_.push_back(&v);
}

bool DragRace::reachable(const Vehicle& v, float distance, float lateral) const {
    const Vec3 to = route_.at(distance, lateral).point;
    const Vec3 from = v.position();
    SegmentHit hit;
    return !walls_.sweep({from.x, from.y, from.z + 0.7f}, {to.x, to.y, from.z + 0.7f}, polygon_kind::Wall, hit);
}

// DragController 0x45d800 / 0x45d970: solange die Taste gedrückt ist, zielt das Auto auf die fernste erreichbare Spur
// in ihrer Richtung; losgelassen auf die nächste Spur jenseits der Ausgangsspur, ein Antippen wechselt also um eine.
void DragRace::choose_lane(size_t i, int key, float distance, float lateral, float look) {
    DragCar& c = cars_[i];
    const Vehicle& v = *vehicles_[i];
    const float ahead = distance + look;
    const std::vector<float> lanes = lanes_.at(ahead);
    if (lanes.empty()) return;
    if (key != 0 && key != c.held) {
        c.origin = c.lane;
        c.held = key;
    }
    if (c.held == 0) {
        c.lane = lanes_.nearest(ahead, c.lane);
        return;
    }
    if (key == c.held) {
        float target = c.lane;
        // Von der Spur am Auto aus Spur für Spur in Tastenrichtung, bis eine Wand dazwischen liegt.
        for (size_t k = 0; k < lanes.size(); ++k) {
            const float l = c.held > 0 ? lanes[k] : lanes[lanes.size() - 1 - k];
            if (float(c.held) * (l - lateral) <= 0 || float(c.held) * (l - c.origin) < kLaneHalf) continue;
            if (!reachable(v, ahead, l)) break;
            target = l;
        }
        c.lane = target;
        return;
    }
    // Losgelassen.
    float best = c.origin, gap = 1e9f;
    for (float l : lanes) {
        if (float(c.held) * (l - c.origin) < kLaneHalf || !reachable(v, ahead, l)) continue;
        if (std::fabs(l - lateral) < gap) gap = std::fabs(l - lateral), best = l;
    }
    c.lane = best;
    c.held = 0;
}

float DragRace::free_distance(size_t i, float lane) const {
    const Vehicle& v = *vehicles_.at(i);
    const RouteSample here = route_.project(v.position());
    const float range = sight(v.speed());
    const float transition = transition_length(v.speed(), lane - here.lateral);
    // Auch das Ende eines weiten Wechsels prüfen, sonst sieht eine ferne Spur frei aus, weil sie nie erreicht wird.
    const float probe = (std::max)(range, transition + kAfterChange);
    Vec3 last[3];
    float z = v.position().z;
    for (int step = 0; float(step) * kProbeStep <= probe; ++step) {
        const float ahead = float(step) * kProbeStep;
        const float t = std::clamp(ahead / transition, 0.0f, 1.0f);
        const float lateral = here.lateral + (lane - here.lateral) * t;
        const RouteSample s = route_.at(here.distance + ahead, lateral);
        SurfaceHit ground;
        if (!walls_.surface_at(s.point.x, s.point.y, z + 3.0f, ground))
            return (std::min)(range, ahead - kProbeStep);  // neben der Straße
        z = ground.height;
        const Vec3 side = lateral_axis(s.tangent) * kHalfWidth;
        const Vec3 mid{s.point.x, s.point.y, z + 0.7f};
        const Vec3 now[3] = {mid - side, mid, mid + side};
        SegmentHit hit;
        for (int k = 0; k < 3; ++k)
            if (ahead > 0 && walls_.sweep(last[k], now[k], polygon_kind::Wall, hit))
                return (std::min)(range, ahead - kProbeStep);
        if (ahead > 0 && walls_.sweep(now[0], now[2], polygon_kind::Wall, hit))
            return (std::min)(range, ahead - kProbeStep);
        for (int k = 0; k < 3; ++k) last[k] = now[k];
    }
    return range;
}

float DragRace::free_ahead(size_t i, float lane) const {
    return (std::min)(free_distance(i, lane), traffic_free(i, lane, sight(vehicles_.at(i)->speed())));
}

float DragRace::traffic_free(size_t i, float lane, float range) const {
    if (!obstacles_ || obstacles_->empty()) return range;
    const Vehicle& v = *vehicles_[i];
    const RouteSample here = route_.project(v.position());
    const float transition = transition_length(v.speed(), lane - here.lateral);
    float free = range;
    for (const RoadObstacle& o : *obstacles_) {
        if (std::fabs(o.height - v.position().z) > 5.0f) continue;
        const float gap = o.distance - here.distance;
        if (gap < -(o.half_length + 2.5f)) continue;
        const float closing = v.speed() - o.speed;
        // Wo Auto und Hindernis sich treffen (Gegen- und Querverkehr).
        const float until = closing > 1.0f ? (std::min)(4.0f, (std::max)(0.0f, gap) / closing) : 0.0f;
        const float meet = gap + o.speed * until;
        const float there = o.lateral + o.lateral_speed * until;
        const float mine = here.lateral + (lane - here.lateral) * std::clamp(meet / transition, 0.0f, 1.0f);
        if (std::fabs(there - mine) >= o.half_width + kHalfWidth + 0.5f) continue;
        free = (std::min)(free, (std::max)(0.0f, meet - o.half_length - 2.5f));
    }
    return free;
}

float DragRace::clear_lane(size_t i) const {
    const DragCar& c = cars_.at(i);
    const Vehicle& v = *vehicles_[i];
    const RouteSample here = route_.project(v.position());
    const float range = sight(v.speed());
    const float near = (std::max)(kPassGap, v.speed() * kPassSeconds);
    // Wertung einer Spur: freie Strecke bis zur Wand oder zum Auto voraus, abzüglich des Wegs dorthin.
    auto score = [&](float lane) {
        float free = (std::min)(free_distance(i, lane), traffic_free(i, lane, range));
        for (size_t k = 0; k < cars_.size(); ++k) {
            if (k == i) continue;
            const RouteSample o = route_.project(vehicles_[k]->position());
            const float d = o.distance - here.distance;
            if (d > -6.0f && d < near && std::fabs(o.lateral - lane) < kLaneHalf) free = (std::min)(free, range * 0.5f);
        }
        return free - kChangeCost * (std::max)(std::fabs(lane - c.lane), std::fabs(lane - here.lateral));
    };
    float best = c.lane, best_score = score(c.lane);
    if (best_score >= (std::max)(kSightMin, v.speed() * kKeepSeconds)) return best;
    // Spuren nah, auf halber Sicht und am Ende der Sicht, dazu halbe Spuren daneben (Lücken zwischen Hindernissen).
    std::vector<float> candidates = {c.lane - 1.75f, c.lane + 1.75f};
    for (const float ahead : {transition_length(v.speed(), 3.5f), range * 0.5f, range})
        for (float lane : lanes_.at(here.distance + ahead)) candidates.push_back(lane);
    for (float lane : candidates) {
        const float s = score(lane);
        if (s > best_score + kKeepBonus) best_score = s, best = lane;
    }
    return best;
}

VehicleControls DragRace::controls(size_t i, const VehicleControls& player, bool running, bool done, float dt) {
    DragCar& c = cars_.at(i);
    Vehicle& v = *vehicles_[i];
    const RouteSample here = route_.project(v.position());
    const float look = std::clamp(v.speed() * kLookPerSpeed, kLookMin, kLookMax);

    VehicleControls out;
    if (!c.ai) {
        out = player;
        out.automatic = false;
        const int key = player.steer > kKeyThreshold ? -1 : (player.steer < -kKeyThreshold ? 1 : 0);
        const bool may = running && !done && v.speed() >= kLaneKeyMinSpeed;
        choose_lane(i, may ? key : 0, here.distance, here.lateral, look);
    } else {
        choose_lane(i, 0, here.distance, here.lateral, look);
        if (running && !done && v.speed() >= kLaneKeyMinSpeed) {
            c.change_wait -= dt;
            if (c.change_wait <= 0) {
                c.lane = clear_lane(i);
                c.blocked = free_ahead(i, c.lane) < v.speed() * kBrakeSeconds;
                c.change_wait = kDecideEvery;
            }
        }
        if (!running) {
            const float e = (v.shift_up_rpm(0) + c.launch_rpm - v.rpm()) / 800.0f;
            c.launch_gas = std::clamp(c.launch_gas + e * dt * 3.0f, 0.0f, 1.0f);
            out.throttle = std::clamp(c.launch_gas + e, 0.0f, 1.0f);
        } else {
            out.throttle = settings_.career ? 1.0f : kAiThrottle[settings_.difficulty];
            // Eigene Regel: beim Anfahren Vollgas. Mit 0.93 und Kupplungsfaktor 0.4 würgen kleine Fronttriebler (GOLF,
            // CIVIC) den Motor ab und bleiben in der Ruhedämpfung hängen.
            if (v.speed() < kLaunchSpeed) out.throttle = 1.0f;
            if (v.engine_heat() >= kAiHeatLift) out.throttle = 0, v.stop_nitrous();
            // Eigene Regel: im höchsten Gang knapp unter der Redline bleiben. Nach dem Gaswegnehmen bei 0.7 allein
            // fällt die Drehzahl hier zu langsam, die Gegner verlören auf der Meile ihre Motoren.
            if (v.gear() >= v.info().transmission.gear_count && v.rpm() >= v.info().engine.redline_rpm - kTopGearMargin)
                out.throttle = 0, v.stop_nitrous();
            if (c.blocked && v.forward_speed() > 15.0f) out.throttle = 0, out.brake = 1;  // eigene Regel: keine Lücke
            c.nitro_wait += dt;
            // Wie im Straßenrennen (race_simulation), im ersten Gang noch nicht.
            if (v.nitrous_left() > 0 && !v.nitrous_on() && v.wheels_on_ground() == 4 && v.gear() >= 2 &&
                v.engine_heat() < kAiHeatLift && !c.blocked && c.nitro_wait >= tuning_.nitro_wait(c.skill)) {
                out.nitrous = true;
                c.nitro_wait = 0;
            }
        }
    }

    // Lenkung auf die Spur.
    const Vec3 target = route_.at(here.distance + look, c.lane).point;
    const Vec3 pos = v.position();
    const float error = wrap_angle(sim::atan2(target.y - pos.y, target.x - pos.x) - v.heading());
    // Gierdämpfung gegen Ausschaukeln nach Stößen. Bei hohem Tempo liegt unter 1 Grad Radeinschlag nichts an
    // (0x460970), kleine Korrekturen bekommen deshalb einen Sockel.
    float steer = error / kFullSteerAngle - v.yaw_rate() * kYawDamping;
    if (std::fabs(steer) > kSteerQuiet) {
        const float base = kSteerBase * std::clamp((v.speed() - 20.0f) / 30.0f, 0.0f, 1.0f);
        steer = std::copysign(base + (1.0f - base) * (std::min)(std::fabs(steer), 1.0f), steer);
    } else {
        steer = 0;
    }
    out.steer = std::clamp(steer, -1.0f, 1.0f);

    if (done) {
        // Ausrollen. Bremse im Stand würde den Rückwärtsgang einlegen, dann hält die Handbremse.
        const bool moving = v.forward_speed() > 3.0f;
        out.throttle = 0;
        out.brake = moving ? 1.0f : 0.0f;
        out.handbrake = moving ? 0.0f : 1.0f;
        out.nitrous = false;
        out.shift = 0;
        out.automatic = true;
    } else if (!running) {
        out.brake = 0;
        out.handbrake = 0;
        out.shift = 0;
        out.nitrous = false;
    }
    return out;
}

void DragRace::after_step(size_t i, bool racing) {
    DragCar& c = cars_.at(i);
    const Vehicle& v = *vehicles_[i];
    const int gear = v.gear();
    // Hochschaltung: Gang höher als vorher und nicht rückwärts (0x433d45), die Güte steht dann noch.
    if (racing && gear > c.last_gear && gear > 0) {
        const float q = v.shift_quality();
        ++c.shifts;
        if (drag::perfect_shift(q)) ++c.perfect;
        c.message = drag::shift_message(q);
        ++c.message_count;
    }
    c.last_gear = gear;
    if (racing && v.missed_shift() && !c.missed_shift) {
        c.message = drag::kMissedShiftLabel;
        ++c.message_count;
    }
    c.missed_shift = v.missed_shift();
    if (!racing) return;
    c.top_speed = (std::max)(c.top_speed, v.speed());
    if (c.status == 0 && v.engine_blown()) c.status = kDragBlownEngine;
}

void DragRace::impact(size_t i, float impulse) {
    DragCar& c = cars_.at(i);
    if (c.status != 0 || impulse < kCrashImpulse) return;
    c.status = kDragTotaled;
    vehicles_[i]->set_engine_heat(kTotaledHeat);
}

}  // namespace nfsu
