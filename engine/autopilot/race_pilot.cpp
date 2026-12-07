#include "autopilot/race_pilot.h"

#include <algorithm>
#include <cmath>

#include "game/ai_line.h"

namespace nfsu::autopilot {
namespace {

constexpr float kStallDistance = 12.0f;  // m, die in kStallTime dazukommen müssen
constexpr float kStallTime = 6.0f;       // s, dann "Zurücksetzen"
constexpr float kRespotPause = 3.0f;     // s zwischen zwei Mal Zurücksetzen (das Rennen sperrt 2 s)
constexpr float kTapPause = 0.25f;       // s zwischen zwei Spurtasten im Drag
constexpr float kDragDecel = 12.0f;      // Drag: m/s², mit denen vor Hindernissen gerechnet wird
constexpr float kDragMargin = 12.0f;     // m Abstand zum Hindernis
constexpr float kDragCrawl = 6.0f;       // m/s, darunter nicht bremsen (Spurwahl braucht Fahrt)
constexpr float kHeatLift = 0.6f;        // Drag: heißer Motor, vom Gas
constexpr float kShiftEarly = 150.0f;    // Drag: U/min vor der Schaltdrehzahl (das Über-Auto dreht schnell hoch)
constexpr float kShiftSpin = 4.0f;       // Drag: m/s Schlupf der Antriebsräder, darüber kein Hochschalten
// Drift je Wiederholung: Tempo (m/s), über dem er das Gas wegnimmt.
constexpr float kDriftSpeed[] = {24.0f, 30.0f, 20.0f, 36.0f, 27.0f, 42.0f};
// Drag je Wiederholung: Höchsttempo (m/s), ob auch die Spur zählt, auf die das Spiel am Spurende zieht, ob er bei
// durchdrehenden Rädern wartet und zurückschaltet, und wie weit er das Gas durchdrückt. Keine Weise gewinnt überall.
constexpr DragStyle kDragStyle[] = {{1e3f, false, false, 1.0f}, {62.0f, false, false, 1.0f}, {1e3f, false, true, 1.0f},
                                    {1e3f, false, true, 0.6f},  {1e3f, true, false, 1.0f},   {1e3f, false, false, 0.6f},
                                    {55.0f, true, false, 1.0f}, {1e3f, true, true, 0.45f}};

void set(ActionState& s, GameAction a, bool on) {
    s.value[static_cast<size_t>(a)] = on ? 1.0f : 0.0f;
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
    style_ = kDragStyle[size_t(attempt) % (sizeof(kDragStyle) / sizeof(kDragStyle[0]))];
    if (sim.drag()) return;  // Drag lenkt über die Spurwahl, ohne Linie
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
                                            kDriftSpeed[size_t(attempt) % (sizeof(kDriftSpeed) / sizeof(float))]);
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
    ActionState s = drift_ ? drive_drift(dt) : drive_road(dt);
    if (wants_respot(dt)) {
        ++respots_;
        set(s, GameAction::Respot, true);
    }
    return s;
}

ActionState RacePilot::drive_road(float dt) {
    const VehicleControls c = road_->drive(dt);
    ActionState s = pad(c);
    nitro_held_ = c.nitrous && !nitro_held_;  // Taste: einmal drücken, dann loslassen
    set(s, GameAction::Nitrous, nitro_held_);
    return s;
}

ActionState RacePilot::drive_drift(float dt) {
    return pad(drift_->drive(*sim_.racer(0).vehicle, dt));
}

// Im Drag fährt das Auto seiner Spur nach; der Spieler wählt die Spur (Antippen = eine weiter), gibt Gas und schaltet.
ActionState RacePilot::drive_drag(float dt) {
    const Vehicle& car = *sim_.racer(0).vehicle;
    const DragRace& drag = *sim_.drag();
    ActionState s;
    if (sim_.race().state() != RaceState::Running) {
        // An der Linie die Anfahrdrehzahl halten.
        const float e = (car.shift_up_rpm(0) - car.rpm()) / 800.0f;
        launch_gas_ = std::clamp(launch_gas_ + e * dt * 3.0f, 0.0f, 1.0f);
        s.value[static_cast<size_t>(GameAction::Throttle)] = std::clamp(launch_gas_ + e, 0.0f, 1.0f);
        return s;
    }
    const DragCar& me = drag.car(0);
    const float lane = drag.clear_lane(0);
    tap_wait_ -= dt;
    if (tap_ != 0) {
        tap_ = 0;  // loslassen: die Spur wechselt um eine
    } else if (tap_wait_ <= 0 && std::fabs(lane - me.lane) > 1.5f && car.speed() > 3.0f) {
        tap_ = lane > me.lane ? 1 : -1;
        tap_wait_ = kTapPause;
    }
    // Lenktaste rechts (negativ) wählt die Spur mit größerer Querablage (game/drag_race controls).
    s.steer_axis = tap_ > 0 ? -1.0f : tap_ < 0 ? 1.0f : 0.0f;
    s.has_steer_axis = true;

    // So schnell, dass vor dem Hindernis noch gebremst werden kann. Geprüft werden die gewünschte Spur, die eigene und
    // die, auf die das Spiel am Ende der eigenen zieht (es wechselt erst 45 m vorher, bei vollem Tempo zu spät).
    float free = drag.free_ahead(0, lane);
    if (style_.check_next) {
        const float here = sim_.race().route().project(car.position()).distance;
        free = (std::min)(free, drag.free_ahead(0, drag.lanes().nearest(here + car.speed() * 2.0f, me.lane)));
    }
    const float room = (std::max)(0.0f, free - kDragMargin);
    const float safe = std::clamp(std::sqrt(2.0f * kDragDecel * room), kDragCrawl, style_.top);
    const bool blocked = car.forward_speed() > safe;
    const bool hot = car.engine_heat() >= kHeatLift;
    const int gear = car.gear();
    const int gears = car.info().transmission.gear_count;
    const bool limit = gear >= gears && car.rpm() >= car.info().engine.redline_rpm - 60.0f;
    const bool gas = !blocked && !(hot && car.speed() > 10.0f) && !limit;
    s.value[static_cast<size_t>(GameAction::Throttle)] = gas ? style_.gas : 0.0f;
    set(s, GameAction::Brake, blocked);

    // Durchdrehende Räder treiben die Drehzahl hoch: dann nicht schalten, sonst klettert der Wagen im Stand in den
    // höchsten Gang und kriecht (mit dem Über-Auto auf 1202: 100 km/h im 5. Gang, zu langsam für die Sprünge).
    float spin = 0;
    for (int i = 0; style_.traction && i < 4; ++i)
        if (car.wheel(i).drive_share > 0) spin = (std::max)(spin, car.wheel(i).slip_speed);
    const bool shift = gear >= 1 && gear < gears && !car.shifting() &&
                       car.rpm() >= car.shift_up_rpm(gear) - kShiftEarly && spin < kShiftSpin;
    // Zu hoch geschaltet (Sprung, Stoß, Bremsen): wieder herunter, wie die Automatik.
    const bool lower = style_.traction && gear >= 2 && !car.shifting() && car.rpm() < car.downshift_floor_rpm(gear);
    shift_held_ = (shift || lower) && !shift_held_;
    set(s, GameAction::ShiftUp, shift_held_ && shift);
    set(s, GameAction::ShiftDown, shift_held_ && !shift);

    const bool boost =
        !blocked && !hot && car.nitrous_left() > 0 && !car.nitrous_on() && gear >= 2 && car.wheels_on_ground() == 4;
    nitro_held_ = boost && !nitro_held_;
    set(s, GameAction::Nitrous, nitro_held_);
    return s;
}

}  // namespace nfsu::autopilot
