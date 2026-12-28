// Style-Punkte der RaceSimulation: füllt je Physikschritt den StyleFrame für game/style_points. Eigene Datei, die
// Regeln stehen dort.
#include <algorithm>
#include <cmath>

#include "assets/chunk.h"
#include "game/race_simulation.h"

namespace nfsu {
namespace {

constexpr int kTrafficIds = 1000;  // Nummern der Verkehrsautos hinter denen der Rennautos

StyleCar style_car(const Vehicle& v, int id) {
    StyleCar c;
    c.id = id;
    c.position = v.position();
    c.velocity = v.velocity();
    c.forward = v.forward();
    c.half_length = v.info().dimensions.x * 0.5f;
    c.half_width = v.info().dimensions.y * 0.5f;
    return c;
}

}  // namespace

void RaceSimulation::setup_style(const ChunkFile& globalb, const RaceSetup& setup) {
    const StyleMode mode = setup.mode == DriveMode::Drift  ? StyleMode::Drift
                           : setup.mode == DriveMode::Drag ? StyleMode::Drag
                           : info_.open                    ? StyleMode::Sprint
                                                           : StyleMode::Circuit;
    style_ = std::make_unique<StylePoints>(load_style_items(globalb), mode);
    style_mode_ = mode;
    time_limit_ = setup.time_trial ? setup.time_limit : 0.0;
    style_direction_ = setup.reverse ? 1 : 0;
    // Höhe des Modellursprungs über dem Boden im Stand, Bezug für die Sprunghöhe.
    const Vec3 p = racers_[0].vehicle->position();
    SurfaceHit hit;
    ride_height_ = collision_->surface_at(p.x, p.y, p.z + 2.0f, hit) ? p.z - hit.height : 0.0f;
}

void RaceSimulation::update_style() {
    const RacerStatus& me = race_->racer(0);
    const int place = drift_[0] ? drift_[0]->player_place() : me.position;
    if (me.finished) {
        StyleFinish f;
        f.checkpoint = me.max_checkpoint;
        f.lap = me.max_lap;
        f.lap_target = race_->lap_target();
        f.place = drift_[0] ? place : me.finish_place;
        f.racers = int(race_->racer_count());
        f.finish_time = me.finish_time;
        f.time_limit = static_cast<float>(time_limit_);
        f.retired = me.retired;
        style_->finish(f);
    } else {
        const Vehicle& v = *racers_[0].vehicle;
        StyleFrame f;
        f.dt = static_cast<float>(step_);
        f.now = clock_;
        f.car = style_car(v, 0);
        f.speed = v.speed();
        f.forward_speed = v.forward_speed();
        f.slip = f.forward_speed < 1.0f ? 0.0f : v.slip_angle();
        f.yaw_rate = v.yaw_rate();
        f.heading = v.heading();
        f.up_z = v.up().z;
        f.wheels_on_ground = v.wheels_on_ground();
        if (f.wheels_on_ground == 0) {
            const Vec3 p = v.position();
            SurfaceHit hit;
            if (collision_->surface_at(p.x, p.y, p.z + 0.5f, hit)) f.height = p.z - hit.height - ride_height_;
        }
        f.running = race_->state() == RaceState::Running;
        f.race_time = race_->race_time();
        f.racers = int(race_->racer_count());
        f.position = place;
        f.checkpoint = me.max_checkpoint;
        f.lap = me.max_lap;
        f.impact = step_impact_[0];
        f.car_impact = (std::max)(step_car_hit_, step_traffic_hit_);
        f.traffic_impact = step_traffic_hit_;
        // Abkürzungszone unter dem Auto (0x43fb50, Auswahl wie die Drift-Zonen: Fahrtrichtung).
        for (size_t z = 0; z < track_.zones.size(); ++z) {
            const TrackZone& zone = track_.zones[z];
            if (zone.type == kShortcutZone && (zone.selector < 0 || zone.selector == style_direction_) &&
                zone.contains(f.car.position.x, f.car.position.y)) {
                f.shortcut = int(z);
                break;
            }
        }
        // Nitro vor dem Start: nicht im Drift und im Drag (0x431c0f).
        f.purge = step_purge_ && race_->state() == RaceState::Countdown && v.nitrous_total() > 0 &&
                  (style_mode_ == StyleMode::Circuit || style_mode_ == StyleMode::Sprint);
        for (size_t i = 1; i < racers_.size(); ++i)
            if (!out_of_race(i)) f.others.push_back(style_car(*racers_[i].vehicle, int(i)));
        if (traffic_)
            for (size_t i = 0; i < traffic_->size(); ++i)
                if (traffic_->visible(i))
                    f.others.push_back(style_car(*traffic_->car(i).vehicle, kTrafficIds + int(i)));
        if (drift_[0]) {
            f.drift.valid = drift_[0]->valid();
            f.drift.gaining = drift_[0]->gaining();
            f.drift.current = drift_[0]->current();
            f.drift.bonus = drift_[0]->bonus();
            f.drift.hit = drift_[0]->hit();
            f.drift.wall = drift_[0]->hit_wall();
        }
        style_->update(f);
    }
    step_car_hit_ = step_traffic_hit_ = 0;
    step_purge_ = false;
}

}  // namespace nfsu
