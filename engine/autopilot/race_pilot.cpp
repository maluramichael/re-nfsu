#include "autopilot/race_pilot.h"

#include <algorithm>
#include <cmath>

#include "game/ai_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStallDistance = 12.0f;   // m, die in kStallTime dazukommen müssen
constexpr float kStallTime = 6.0f;        // s, dann "Zurücksetzen"
constexpr float kRescueAfter = 3.0f;      // Drift: s ohne Fortschritt, dann fährt der Straßenfahrer
constexpr float kRescueDistance = 40.0f;  // Drift: m, die er weiterbringt, dann wieder driften
constexpr float kRespotPause = 3.0f;      // s zwischen zwei Mal Zurücksetzen (das Rennen sperrt 2 s)
// Drift je Wiederholung: Tempo (m/s), über dem er das Gas wegnimmt. Ungerade Wiederholungen bewerten die
// Probefahrten mit eigener Schätzung statt mit der Wertung des Spiels.
constexpr float kDriftSpeed[] = {24.0f, 30.0f, 20.0f, 36.0f, 27.0f, 42.0f};
void set(ActionState& s, GameAction a, bool on) {
    s.value[static_cast<size_t>(a)] = on ? 1.0f : 0.0f;
}

// #4008: L1RA nordwärts auf die Baustellenrampe (Strecke 1006 rückwärts). Dahinter steht XB_CONSTRUCTIONSECTIONB,
// ein Modell ohne Kollision mit Unterkante z 60,5. Serienauto und Stufe 3 fliegen darunter durch (z bis 57), das
// Über-Auto ab etwa 200 km/h mittendurch; der Fahrer hält davor höchstens 162 km/h.
constexpr float kRampSpeed = 45.0f;  // m/s
bool before_construction_ramp(const RaceSimulation& sim, const Vehicle& car) {
    const Vec3 p = car.position();
    return sim.track_info().region == "L1RA" && car.forward().y > 0 && p.x > 600 && p.x < 740 && p.y > -420 &&
           p.y < -180 && p.z < 50;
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
    drift_ = std::make_unique<DriftPlanner>(route, sim.collision(), *line_,
                                            kDriftSpeed[size_t(attempt) % (sizeof(kDriftSpeed) / sizeof(float))], sim,
                                            attempt % 2 == 0);  // jede zweite Wiederholung schätzt wieder selbst
}

bool RacePilot::wants_respot(float dt) {
    const RacerStatus& me = sim_.race().racer(0);
    const float driven = me.progress * sim_.race().route().length();
    respot_wait_ -= dt;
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
    const Vehicle& car = *sim_.racer(0).vehicle;
    const RacerStatus& me = sim_.race().racer(0);
    // Zurückgesetzt (von uns oder vom Rennen): der Fahrer beginnt an der neuen Stelle.
    const Vec3 p = car.position();
    const Vec3 moved = p - last_position_;
    if (has_position_ && dot(moved, moved) > 225.0f + car.speed() * car.speed() * dt * dt * 4.0f) {
        if (road_) road_->reset();
        if (rescue_) rescue_->reset();
        if (drift_) drift_->reset();
        // Von der neuen Stelle aus messen, sie liegt meist hinter der alten.
        best_distance_ = me.progress * sim_.race().route().length();
        stalled_for_ = 0;
    }
    last_position_ = p;
    has_position_ = true;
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
    if (car.speed() > kRampSpeed && before_construction_ramp(sim_, car)) c.throttle = 0, c.brake = 1, c.nitrous = false;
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
        if (!rescue_) rescue_ = std::make_unique<RoadPlanner>(sim_, 0);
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
