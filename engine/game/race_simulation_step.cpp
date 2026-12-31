// One physics step of the race: the controls of every racer, its step, the walls and car against car.
#include <algorithm>

#include "game/race_simulation.h"

namespace nfsu {
namespace {

// AI commands to the driving physics: the same steering direction (both positive = heading grows = left, y left).
// Reverse: with the automatic Vehicle puts in reverse gear at a standstill with the brake and then swaps throttle
// and brake (vehicle.cpp update_gearbox), so the wish for throttle goes on the brake.
VehicleControls to_vehicle(const DriveControls& d) {
    VehicleControls v;
    v.steer = std::clamp(d.steer, -1.0f, 1.0f);
    v.wheel_angle = d.wheel_angle;
    v.reverse_gear = d.reverse_gear;
    if (d.reverse) {
        v.brake = d.throttle;
    } else {
        v.throttle = d.throttle;
        v.brake = d.brake;
    }
    v.automatic = true;
    return v;
}

}  // namespace

// 0x44b378: the players (also those of another game), drag races and cars that are out of the race use the full
// physics, the opponents the simple one. They start with the full one, because until the start its time never runs down
// (0x44b372).
void RaceSimulation::choose_mover(size_t i, bool running) {
    SimRacer& r = racers_[i];
    if (!running) r.mover.full_for_a_while();
    const bool full = human(i) || r.remote || drag_ || race_->racer(i).finished || out_of_race(i);
    r.mover.update(*r.vehicle, full ? Mover::Full : Mover::Mellow, static_cast<float>(step_));
}

void RaceSimulation::physics_step(bool running) {
    const auto step = static_cast<float>(step_);
    update_slipstream();
    update_catch_up();
    if (traffic_) traffic_->obstacles(obstacles_);
    forecasts_.clear();
    if (traffic_ && drag_) traffic_->forecast(forecasts_);
    if (train_ && drag_) train_->forecast(forecasts_);
    update_rivals();
    for (size_t i = 0; i < racers_.size(); ++i) step_racer(i, running, step);
    collide_cars(running);
    if (traffic_) step_traffic(running);
    if (train_) step_train(*train_, running);
    if (plane_) step_plane(*plane_);
    step_props();
    collect_body_contacts();
    for (SimRacer& r : racers_) {
        const EndTouches touched = r.vehicle->take_end_touches();
        r.front_touch.update(touched.front, step_);
        r.rear_touch.update(touched.rear, step_);
    }
    clock_ += step;
    for (size_t p = 0; p < humans_; ++p)
        if (drift_[p]) update_drift(p);
    update_style();
    step_impact_ = {};
}

void RaceSimulation::step_racer(size_t i, bool running, float step) {
    SimRacer& r = racers_[i];
    if (out_of_race(i)) {
        r.knocked_for += step;
        if (r.knocked_for >= kKnockoutFade) return;  // gone: no driving physics any more
    }
    if (r.remote) r.remote->before_step(*r.vehicle, step);
    // Before the start PhysicsMover 0x477e09 holds every car by its impulse (Vehicle::set_pre_race); the player can
    // give gas meanwhile, the drive turns freely. Set before the drivers: the check driver plans with a copy.
    r.vehicle->set_pre_race(!running);
    // Race::SetRaceStage 0x434b50 enables the start line for every race mode before the start.
    r.vehicle->set_start_line(!running);
    VehicleControls c = racer_controls(i, running, step);
    r.last_controls = c;
    if (running && r.ai && !human(i)) update_rubber_band(i);
    if (running && r.ai) add_ai_nitrous(r, c, step);
    choose_mover(i, running);
    r.vehicle->step(c, step);
    if (i == 0 && running) player_meters_ += state_of(0).speed() * step;
    const float wall = resolve_walls(*r.vehicle);
    if (human(i) && wall > step_impact_[i]) step_impact_[i] = wall, step_wall_[i] = true;
    if (drag_) {
        const bool racing = running && can_crash(i);
        // 0x465d00: in drag it does not matter what the car ran into, the road counts as well.
        if (racing) drag_->impact(i, (std::max)(wall, r.vehicle->road_impulse()), CrashInto::Wall);
        drag_->after_step(i, racing && !race_->racer(i).finished);
    }
}

// What racer i drives with in this step: the other game, the drag rules, the AI, the check driver or the player.
VehicleControls RaceSimulation::racer_controls(size_t i, bool running, float step) {
    const SimRacer& r = racers_[i];
    VehicleControls c;
    VehicleControls& held = player_controls_[human(i) ? i : 0];
    if (r.remote) {
        c = r.remote->controls();
    } else if (drag_) {
        c = drag_->controls(i, held, running, race_->racer(i).finished, step);
        if (human(i)) held.shift = 0, held.nitrous = false;
    } else if (r.ai) {
        c = to_vehicle(r.ai->update(state_of(i), step, running));
    } else if (r.pilot) {
        if (running) c = r.pilot->drive(*r.vehicle);
    } else {
        c = held;
        held.shift = 0;
        held.nitrous = false;
    }
    if (running) return c;
    if (i == 0 && c.nitrous) step_purge_ = true;
    c.shift = 0;
    c.nitrous = false;
    if (r.ai || r.pilot) {
        // Own rule for the AI and the check driver: stand on the handbrake in the countdown. The brake alone would put
        // in reverse gear at a standstill (0x461a60) and roll backwards within what 0x477e09 lets through.
        c.throttle = 0;
        c.brake = 0;
        c.handbrake = 1;
    }
    return c;
}

// Nitrous of the AI (0x44cac0 with the waiting time 0x462b30): all four wheels on the ground (+0x3cc == 4), at least
// second gear ([0x700784] on the street), the waiting time of the skill is over. Not rebuilt: the look for a wall per
// contact (0x466500), 0x44cb90 and 0x44cca0 (not read) and the release on the last straight. While it passes somebody
// only the waiting time counts (0x44f6c0).
void RaceSimulation::add_ai_nitrous(SimRacer& r, VehicleControls& c, float step) {
    r.nitro_wait += step;
    const Vehicle& v = *r.vehicle;
    const bool ready = v.wheels_on_ground() == 4 && v.gear() >= 2;
    if (v.nitrous_left() > 0 && !v.nitrous_on() && (ready || r.ai->wants_nitrous()) &&
        r.nitro_wait >= ai_tuning_.nitro_wait(r.skill)) {
        c.nitrous = true;
        r.nitro_wait = 0;
    }
}

// Car against car after all steps (Vehicle::collide), every pair once.
void RaceSimulation::collide_cars(bool running) {
    for (RoadRacer& r : rivals_) r.touches.clear();
    for (size_t i = 0; i < racers_.size(); ++i)
        for (size_t k = i + 1; k < racers_.size(); ++k) {
            // Opponents out of the race touch nobody any more (a guess, they are only a blinking picture then).
            float j = 0;
            if (out_of_race(i) || out_of_race(k) || !Vehicle::collide(*racers_[i].vehicle, *racers_[k].vehicle, &j))
                continue;
            car_contact(i, k, j, running);
        }
}

// Cars i and k touched with impulse j.
void RaceSimulation::car_contact(size_t i, size_t k, float j, bool running) {
    ++car_contacts_;
    rivals_[i].touches.push_back(k);
    rivals_[k].touches.push_back(i);
    if (drag_ && running) {
        if (can_crash(i)) drag_->impact(i, j, CrashInto::Car);
        if (can_crash(k)) drag_->impact(k, j, CrashInto::Car);
    }
    if (i == 0 && racers_[k].remote) racers_[k].remote->bumped(j);
    if (human(i)) racers_[k].mover.full_for_a_while();
    for (const size_t p : {i, k}) {
        if (!human(p)) continue;
        player_impact_[p] = (std::max)(player_impact_[p], j);
        if (p == 0) step_car_hit_ = (std::max)(step_car_hit_, j);
        if (j > step_impact_[p]) step_impact_[p] = j, step_wall_[p] = false;
    }
}

}  // namespace nfsu
