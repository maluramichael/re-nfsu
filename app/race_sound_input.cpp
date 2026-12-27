#include "race_sound_input.h"

#include <algorithm>
#include <cmath>

#include "audio/game_sounds.h"

namespace nfsu::app {

void add_sound_event(audio::RaceSoundInput& in, const RaceEvent& event) {
    if (event.type == RaceEventType::Countdown) in.countdown = event.value;
    if (event.type == RaceEventType::Go) in.go = true;
}

void fill_sound_input(audio::RaceSoundInput& in, RaceSimulation& sim, float car_impact) {
    const Vehicle& v = *sim.racer(0).vehicle;
    in.speed = v.speed();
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

std::vector<audio::EngineCar> engine_cars(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types) {
    constexpr size_t kEnginePath = 2;  // UpgradeSpec::level
    std::vector<audio::EngineCar> out;
    for (size_t i = 0; i < sim.racer_count(); ++i) {
        const SimRacer& r = sim.racer(i);
        audio::EngineCar car;
        car.level = std::clamp(r.upgrades.level[kEnginePath], 0, 3);
        for (const CarTypeInfo& type : types) {
            if (type.name != r.car) continue;
            car.family = (std::max)(0, audio::engine_family_for_car(type.index));
            car.info = type.engine_sound[static_cast<size_t>(car.level)];
        }
        out.push_back(car);
    }
    return out;
}

void fill_engine_frame(audio::EngineFrame& frame, const RaceSimulation& sim, const CameraView& camera,
                       audio::EngineView view) {
    frame.cars.resize(sim.racer_count());
    for (size_t i = 0; i < sim.racer_count(); ++i) {
        const SimRacer& r = sim.racer(i);
        const Vehicle& v = *r.vehicle;
        const EngineInfo& e = v.info().engine;
        const auto& ratios = v.info().transmission.ratios;
        audio::EngineCarState& car = frame.cars[i];
        const float most = *std::max_element(e.torque.begin(), e.torque.end());
        car.drive.rpm = std::clamp(v.rpm() / (std::max)(1.0f, e.max_rpm), 0.0f, 1.0f) * 10000.0f;
        car.drive.torque = most > 0 ? std::clamp(v.engine_output() / most, 0.0f, 1.0f) * 100.0f : 0.0f;
        car.drive.throttle = std::clamp(r.last_controls.throttle, 0.0f, 1.0f);
        car.drive.gear = v.gear() + 1;
        const int gear = std::clamp(car.drive.gear, 0, static_cast<int>(ratios.size()) - 1);
        car.drive.ratio = std::fabs(ratios[static_cast<size_t>(gear)]);
        car.position = v.position();
        car.forward = v.forward();
        car.audible = !sim.race().racer(i).knocked_out || r.knocked_for < RaceSimulation::kKnockoutFade;
    }
    frame.ear = camera.eye;
    frame.look = camera.target - camera.eye;
    frame.view = view;
}

}  // namespace nfsu::app
