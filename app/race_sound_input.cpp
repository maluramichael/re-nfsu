#include "race_sound_input.h"

#include <algorithm>
#include <cmath>

namespace nfsu::app {

void add_sound_event(audio::RaceSoundInput& in, const RaceEvent& event) {
    if (event.type == RaceEventType::Countdown) in.countdown = event.value;
    if (event.type == RaceEventType::Go) in.go = true;
}

void fill_sound_input(audio::RaceSoundInput& in, RaceSimulation& sim, float throttle, float car_impact) {
    const Vehicle& v = *sim.racer(0).vehicle;
    const EngineInfo& e = v.info().engine;
    in.speed = v.speed();
    in.rpm_fraction = (v.rpm() - e.idle_rpm) / (std::max)(1.0f, e.max_rpm - e.idle_rpm);
    in.throttle = throttle;
    // Quer rutschen kann nur ein fahrendes Auto; im Stand ist der Schräglaufwinkel ohne Aussage.
    const bool rolling = v.speed() > 3.0f;
    for (int k = 0; k < 4; ++k) {
        const WheelState& w = v.wheel(k);
        audio::WheelSound& s = in.wheels[static_cast<size_t>(k)];
        s.grounded = w.grounded;
        s.surface = w.surface;
        s.slip_long = w.slip_speed;
        s.slip_side = rolling ? v.speed() * std::sin(w.slip_angle) : 0.0f;
    }
    in.shifting = v.shifting();
    in.nitrous = v.nitrous_on();
    const RaceSimulation::WallHit wall = sim.take_player_wall();
    in.wall_contact = wall.touched;
    in.wall_impact = wall.impact;
    in.car_impact = car_impact;
}

}  // namespace nfsu::app
