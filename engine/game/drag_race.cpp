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
constexpr float kTrainCrashImpulse = 15.0f;             // 0x6b72cc: the same for TrainEngine and TrainCar
constexpr float kTotaledHeat = 1.5f;                    // 0x465d00
constexpr float kAiHeatLift = 0.7f;                     // 0x45ffb0: Gegner gehen vom Gas
constexpr float kHumanWindow[3] = {3.0f, 1.5f, 1.0f};   // 0x6b70e0: Fensterfaktor des Menschen je Schwierigkeit
constexpr float kAiClutch[3] = {0.4f, 0.8f, 1.0f};      // 0x6b70ec: Kupplungsfaktor der Gegner
constexpr float kAiThrottle[3] = {0.93f, 0.97f, 1.0f};  // 0x6b7c20: pedal limit of the opponents

// Eigene Werte (Spurfolger und Ausweichen, im Spiel fährt die Aktions-KI auf dem Straßennetz).
constexpr float kLookPerSpeed = 0.6f, kLookMin = 8.0f, kLookMax = 45.0f;
constexpr float kFullSteerAngle = 0.25f;  // rad Kursfehler für vollen Einschlag
constexpr float kYawDamping = 0.8f;       // Einschlag je rad/s Gierrate
constexpr float kSteerQuiet = 0.03f, kSteerBase = 0.2f;
constexpr float kKeyThreshold = 0.5f;    // Lenkeingabe, ab der sie als Spurtaste gilt
constexpr float kLaneHalf = 1.8f;        // m: gleiche Spur
constexpr float kDecideEvery = 0.1f;     // s zwischen zwei Spurentscheidungen
constexpr float kStanding = 0.5f;        // m/s, below it the brake would go into reverse
constexpr float kBraking = 9.0f;         // m/s², what the opponents count on when they brake
constexpr float kStopping = 10.0f;       // m/s², own rule: a stop every car manages, stock cars reach 10 to 15
constexpr float kHardestStop = 13.0f;    // m/s², from here on a stop would end in the train
constexpr float kStopMargin = 12.0f;     // m
constexpr float kBrakeSeconds = 1.2f;    // ohne so viel freie Fahrt wird gebremst
constexpr float kTopGearMargin = 50.0f;  // U/min unter der Redline im höchsten Gang
constexpr float kLaunchSpeed = 8.0f;     // m/s, darunter Vollgas

// Point ahead the car steers to.
float look_ahead(float speed) {
    return std::clamp(speed * kLookPerSpeed, kLookMin, kLookMax);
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
    settings_.pedal_limit_row = std::clamp(settings_.pedal_limit_row, 0, 2);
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
    if (!path_) {
        const auto path = std::make_shared<DragPath>(route_, walls_, lanes_, v.position());
        path->add_props(route_, props_);
        path_ = path;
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

float DragRace::reset_lane(size_t i) const {
    return lanes_.nearest(route_.project(vehicles_.at(i)->position()).distance, cars_.at(i).lane);
}

LaneUser DragRace::lane_user(size_t i) const {
    const Vehicle& v = *vehicles_.at(i);
    const RouteSample here = route_.project(v.position());
    const Vec3 across = lateral_axis(here.tangent);
    const float along = dot(v.velocity(), here.tangent);
    LaneUser u;
    u.distance = here.distance;
    u.lateral = here.lateral;
    u.slope = dot(v.velocity(), across) / (std::max)(along, 1.0f);
    u.speed = v.speed();
    u.lane = cars_.at(i).lane;
    u.half_length = v.info().dimensions.x * 0.5f;
    u.height = v.position().z;
    return u;
}

DragWay DragRace::best_way(size_t i) const {
    std::vector<LaneUser> rivals;
    for (size_t k = 0; k < cars_.size(); ++k)
        if (k != i) rivals.push_back(lane_user(k));
    LaneUser me = lane_user(i);
    const float look = look_ahead(me.speed);
    DragWay way = path_->plan(me, look, rivals, traffic_);
    const float square = me.speed * me.speed;
    if (way.train < square / (2 * kStopping) + kStopMargin) {
        // Too near to stop: only at full speed there is a chance to get past in front of it.
        way.stop = cars_[i].stopping || way.train > square / (2 * kHardestStop);
        return way;
    }
    if (way.free >= me.speed * kBrakeSeconds) return way;
    // No way through at this speed: look for one while braking, a car that crosses is then gone in time.
    me.braking = kBraking;
    way = path_->plan(me, look, rivals, traffic_);
    way.brake = true;
    return way;
}

VehicleControls DragRace::controls(size_t i, const VehicleControls& player, bool running, bool done, float dt) {
    DragCar& c = cars_.at(i);
    Vehicle& v = *vehicles_[i];
    const RouteSample here = route_.project(v.position());
    const float look = look_ahead(v.speed());

    VehicleControls out;
    if (!c.ai) {
        out = player;
        out.automatic = false;
        const int key = player.steer > kKeyThreshold ? -1 : (player.steer < -kKeyThreshold ? 1 : 0);
        const bool may = running && !done && v.speed() >= kLaneKeyMinSpeed;
        choose_lane(i, may ? key : 0, here.distance, here.lateral, look);
    } else {
        // While it races, an opponent may also stay between two lanes.
        if (!running || done || (v.speed() < kLaneKeyMinSpeed && !c.stopping))
            choose_lane(i, 0, here.distance, here.lateral, look);
        else
            decide_way(i, dt);
        out = running ? race_pedals(i, dt) : launch_pedals(i, dt);
    }
    out.steer = steer_to_lane(v, here.distance + look, c.lane);
    if (done) {
        // Roll out. The brake at a standstill would put in reverse, then the handbrake holds.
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

void DragRace::decide_way(size_t i, float dt) {
    DragCar& c = cars_.at(i);
    c.change_wait -= dt;
    if (c.change_wait > 0) return;
    const DragWay way = best_way(i);
    c.lane = way.lane;
    c.blocked = way.brake;
    c.stopping = way.stop;
    c.change_wait = kDecideEvery;
}

// Before the start: gas towards the launch rpm.
VehicleControls DragRace::launch_pedals(size_t i, float dt) {
    DragCar& c = cars_.at(i);
    const Vehicle& v = *vehicles_[i];
    VehicleControls out;
    const float e = (v.shift_up_rpm(0) + c.launch_rpm - v.rpm()) / 800.0f;
    c.launch_gas = std::clamp(c.launch_gas + e * dt * 3.0f, 0.0f, 1.0f);
    out.throttle = std::clamp(c.launch_gas + e, 0.0f, 1.0f);
    return out;
}

VehicleControls DragRace::race_pedals(size_t i, float dt) {
    DragCar& c = cars_.at(i);
    Vehicle& v = *vehicles_[i];
    VehicleControls out;
    out.throttle = kAiThrottle[settings_.pedal_limit_row];
    // Own rule: full throttle at the launch of a quick race. With 0.93 and the clutch factor 0.4 small cars
    // (GOLF, CIVIC) stall and stay stuck. The career has no clutch factor and does not need the rule.
    if (!settings_.career && v.speed() < kLaunchSpeed) out.throttle = 1.0f;
    if (v.engine_heat() >= kAiHeatLift) out.throttle = 0, v.stop_nitrous();
    // Own rule: stay just below the redline in the top gear. Lifting off at 0.7 alone lets the rpm fall too slowly
    // here, the opponents would lose their engines on the mile.
    if (v.gear() >= v.info().transmission.gear_count && v.rpm() >= v.info().engine.redline_rpm - kTopGearMargin)
        out.throttle = 0, v.stop_nitrous();
    if (c.blocked && v.forward_speed() > 15.0f) out.throttle = 0, out.brake = 1;  // own rule: no gap
    if (c.stopping) out.throttle = 0, out.brake = v.forward_speed() > kStanding ? 1.0f : 0.0f, v.stop_nitrous();
    c.nitro_wait += dt;
    // As in the street race (race_simulation), not yet in first gear.
    if (v.nitrous_left() > 0 && !v.nitrous_on() && v.wheels_on_ground() == 4 && v.gear() >= 2 &&
        v.engine_heat() < kAiHeatLift && !c.blocked && !c.stopping && c.nitro_wait >= tuning_.nitro_wait(c.skill)) {
        out.nitrous = true;
        c.nitro_wait = 0;
    }
    return out;
}

// Steering onto the lane at distance on the route.
float DragRace::steer_to_lane(const Vehicle& v, float distance, float lane) const {
    const Vec3 target = route_.at(distance, lane).point;
    const Vec3 pos = v.position();
    const float error = wrap_angle(sim::atan2(target.y - pos.y, target.x - pos.x) - v.heading());
    // Yaw damping against rocking after bumps. At high speed nothing happens below 1 degree of wheel angle
    // (0x460970), so small corrections get a base.
    float steer = error / kFullSteerAngle - v.yaw_rate() * kYawDamping;
    if (std::fabs(steer) > kSteerQuiet) {
        const float base = kSteerBase * std::clamp((v.speed() - 20.0f) / 30.0f, 0.0f, 1.0f);
        steer = std::copysign(base + (1.0f - base) * (std::min)(std::fabs(steer), 1.0f), steer);
    } else {
        steer = 0;
    }
    return std::clamp(steer, -1.0f, 1.0f);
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

void DragRace::impact(size_t i, float impulse, CrashInto into) {
    DragCar& c = cars_.at(i);
    const float limit = into == CrashInto::Train ? kTrainCrashImpulse : kCrashImpulse;
    if (impulse < limit) return;
    c.totaled = true;
    if (c.status != 0) return;
    c.status = kDragTotaled;
    c.hit_car = into == CrashInto::Car;
    vehicles_[i]->set_engine_heat(kTotaledHeat);
}

}  // namespace nfsu
