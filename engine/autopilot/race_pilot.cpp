#include "autopilot/race_pilot.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "autopilot/drift_planner.h"
#include "autopilot/drift_search.h"
#include "game/ai_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStallDistance = 12.0f;   // m, die in kStallTime dazukommen müssen
constexpr float kStallTime = 6.0f;        // s, dann "Zurücksetzen"
constexpr float kRescueAfter = 3.0f;      // Drift: s ohne Fortschritt, dann fährt der Straßenfahrer
constexpr float kRescueDistance = 40.0f;  // Drift: m, die er weiterbringt, dann wieder driften
constexpr float kRespotPause = 3.0f;      // s zwischen zwei Mal Zurücksetzen (das Rennen sperrt 2 s)
// Drift: the first attempt is the search (DriftSearch). It wins all 19 drift events without the over-car (NFS-6482).
// Every further attempt drives another way with DriftPlanner: the speed (m/s) above which it lifts off, and whether the
// probe runs are judged by the game's drift scoring or by its own estimate. The first of these wins 17 of the 19, and
// with the over-car all of them with hardly a wall touched (NFS-6950).
struct DriftTry {
    float speed;
    bool game_score;
};
constexpr DriftTry kDriftTries[] = {{36.0f, false}, {33.0f, false}, {42.0f, true}, {30.0f, false},
                                    {24.0f, true},  {20.0f, false}, {27.0f, true}};

std::unique_ptr<DriftDriver> drift_driver(const AiDriver& line, const RaceSimulation& sim, int attempt) {
    const size_t way = static_cast<size_t>(attempt) % (1 + std::size(kDriftTries));
    if (way == 0) return std::make_unique<DriftSearch>(line, sim);
    const DriftTry& t = kDriftTries[way - 1];
    return std::make_unique<DriftPlanner>(line, sim, t.speed, t.game_score);
}

void set(ActionState& s, GameAction a, bool on) {
    s.value[static_cast<size_t>(a)] = on ? 1.0f : 0.0f;
}

// Kuppen und Rampen, hinter denen nur das Über-Auto fliegt (Serienauto bleibt unten): Kasten davor, Fahrtrichtung und
// Höchsttempo. #4008: Baustellenrampe in L1RA, dahinter XB_CONSTRUCTIONSECTIONB ohne Kollision (Unterkante z 60,5).
// #4013: Die Verfolgerkamera flog mit dem Auto durch Brückenträger (Kuppe bei x 960) und durch Rohre (1102 rückwärts).
struct Crest {
    Vec3 lo{}, hi{};
    Vec3 heading{};
    float speed = 0;  // m/s
};
constexpr Crest kCrests[] = {
    {{600, -420, 0}, {740, -180, 50}, {0, 1, 0}, 45.0f},
    {{955, -630, 0}, {1330, -585, 66}, {-1, 0, 0}, 52.0f},
    {{1340, -310, 0}, {1545, -240, 67}, {1, 0, 0}, 42.0f},
};

bool too_fast_for_crest(const RaceSimulation& sim, const Vehicle& car) {
    if (sim.track_info().region != "L1RA") return false;
    const Vec3 p = car.position();
    return std::any_of(std::begin(kCrests), std::end(kCrests), [&](const Crest& c) {
        return car.speed() > c.speed && dot(car.forward(), c.heading) > 0 && p.x > c.lo.x && p.x < c.hi.x &&
               p.y > c.lo.y && p.y < c.hi.y && p.z > c.lo.z && p.z < c.hi.z;
    });
}

ActionState pad(const VehicleControls& c) {
    ActionState s;
    s.value[static_cast<size_t>(GameAction::Throttle)] = c.throttle;
    s.value[static_cast<size_t>(GameAction::Brake)] = c.brake;
    s.value[static_cast<size_t>(GameAction::Handbrake)] = c.handbrake;
    s.steer_axis = std::clamp(c.steer, -1.0f, 1.0f);
    s.has_steer_axis = true;
    return s;
}

}  // namespace

RacePilot::RacePilot(const RaceSimulation& sim, int attempt) : sim_(sim) {
    if (sim.drag()) {  // Drag lenkt über die Spurwahl, ohne Linie
        drag_ = std::make_unique<DragPlanner>(sim, attempt);
        return;
    }
    if (!sim.drift()) {
        road_ = std::make_unique<RoadPlanner>(sim, attempt);
        return;
    }
    const Route& route = sim.race().route();
    const Vehicle& car = *sim.racer(0).vehicle;
    line_ = std::make_unique<AiDriver>(route, AiSettings{}, &sim.track());
    const float from = route.project(car.position()).distance;
    line_->follow_line(build_ai_corridor(route, sim.collision(), sim.track().zones, car.position(), from), from,
                       ai_ground_probe(sim.collision()));
    drift_ = drift_driver(*line_, sim, attempt);
    // Built at the start: from a stuck car its line can begin on the wrong level of a track that crosses itself (1308).
    rescue_ = std::make_unique<RoadPlanner>(sim, 0);
}

bool RacePilot::wants_respot(float dt) {
    const RacerStatus& me = sim_.race().racer(0);
    const float driven = me.progress * sim_.race().route().length();
    respot_wait_ -= dt;
    // Backing out of a dead end is no lost ground: what counts is how far he gets from there. The time runs on.
    best_distance_ = (std::min)(best_distance_, driven);
    if (driven > best_distance_ + kStallDistance) {
        best_distance_ = driven;
        stalled_for_ = 0;
        return false;
    }
    stalled_for_ += dt;
    if (stalled_for_ < kStallTime || respot_wait_ > 0) return false;
    stalled_for_ = 0;
    respot_wait_ = kRespotPause;
    return true;
}

ActionState RacePilot::drive(float dt) {
    const RacerStatus& me = sim_.race().racer(0);
    // Reset (by us or by the race): the driver starts anew from there. The wait for the next reset only ever grows when
    // there was one. The distance does not show it, a reset can move the car by a few metres only.
    const double reset_hold = sim_.race().reset_hold(0);
    if (reset_hold > last_reset_hold_) {
        if (road_) road_->reset();
        if (drift_) {
            drift_->reset();
            rescue_->reset();
        }
        // Von der neuen Stelle aus messen, sie liegt meist hinter der alten.
        best_distance_ = me.progress * sim_.race().route().length();
        stalled_for_ = 0;
    }
    last_reset_hold_ = reset_hold;
    if (me.finished) return ActionState{};
    if (sim_.drag()) return drive_drag(dt);
    if (sim_.race().state() != RaceState::Running) return ActionState{};
    ActionState s = drift_ ? drive_drift(dt) : drive_road(*road_, dt);
    if (wants_respot(dt)) {
        ++respots_;
        set(s, GameAction::Respot, true);
    }
    return s;
}

ActionState RacePilot::drive_road(RoadPlanner& road, float dt) {
    VehicleControls c = road.drive(dt);
    const Vehicle& car = *sim_.racer(0).vehicle;
    if (too_fast_for_crest(sim_, car)) c.throttle = 0, c.brake = 1, c.nitrous = false;
    ActionState s = pad(c);
    nitro_held_ = c.nitrous && !nitro_held_;  // Taste: einmal drücken, dann loslassen
    set(s, GameAction::Nitrous, nitro_held_);
    return s;
}

ActionState RacePilot::drive_drift(float dt) {
    // Der Drift-Fahrer kann nicht zurücksetzen und fährt sich an Wänden fest, auch nach "Zurücksetzen" wieder an
    // derselben Stelle (1305). Dann holt ihn der Straßenfahrer heraus.
    const float driven = sim_.race().racer(0).progress * sim_.race().route().length();
    if (!rescuing_ && stalled_for_ > kRescueAfter) {
        rescuing_ = true;
        rescue_until_ = best_distance_ + kRescueDistance;
        rescue_->reset();
    }
    if (rescuing_ && driven > rescue_until_) {
        rescuing_ = false;
        drift_->reset();
    }
    if (rescuing_) return drive_road(*rescue_, dt);
    return pad(drift_->drive(*sim_.racer(0).vehicle, dt));
}

// Im Drag fährt das Auto seiner Spur nach; der Spieler wählt die Spur (Antippen = eine weiter), gibt Gas und schaltet.
ActionState RacePilot::drive_drag(float dt) {
    const Vehicle& car = *sim_.racer(0).vehicle;
    if (sim_.race().state() != RaceState::Running) {
        // An der Linie die Anfahrdrehzahl halten.
        ActionState s;
        const float e = (car.shift_up_rpm(0) - car.rpm()) / 800.0f;
        launch_gas_ = std::clamp(launch_gas_ + e * dt * 3.0f, 0.0f, 1.0f);
        s.value[static_cast<size_t>(GameAction::Throttle)] = std::clamp(launch_gas_ + e, 0.0f, 1.0f);
        return s;
    }
    return drag_->drive();
}

}  // namespace nfsu::autopilot
