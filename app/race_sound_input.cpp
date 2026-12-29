#include "race_sound_input.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "audio/game_sounds.h"
#include "fx/car_effects.h"

namespace nfsu::app {
namespace {

const CarTypeInfo* find_type(const std::vector<CarTypeInfo>& types, const std::string& car) {
    const auto found = std::find_if(types.begin(), types.end(), [&](const CarTypeInfo& t) { return t.name == car; });
    return found == types.end() ? nullptr : &*found;
}

// Car types with the horn of a truck (0x524940).
bool has_large_horn(int car_index) {
    switch (car_index) {
        case 0x16:
        case 0x18:
        case 0x1a:
        case 0x1b:
        case 0x1e:
        case 0x1f:
        case 0x20:
            return true;
        default:
            return false;
    }
}

// What the ground under the first wheel on it makes of the bump stops: row 4 of the surface effects (0x428bde).
void fill_bottom_out(audio::RaceSoundInput& in, const Vehicle& car) {
    constexpr size_t kBottomOutRow = 4;
    in.bottom_out_total = car.bottom_out_total();
    size_t ground = 0;
    while (ground < in.wheels.size() && !in.wheels[ground].grounded) ++ground;
    if (ground == in.wheels.size()) return;
    const auto surface = static_cast<size_t>(std::clamp(in.wheels[ground].surface, 0, fx::kSurfaceCount - 1));
    const fx::SurfaceEffects::Row& row = fx::kSurfaceEffects[surface].rows[kBottomOutRow];
    in.bottom_out_from = row.min;
    in.bottom_out_full = row.max;
}

Vec3 place_of(const Mat4& frame) {
    return {frame.m[3][0], frame.m[3][1], frame.m[3][2]};
}

void fill_wrecks(audio::RaceSoundInput& in, const RaceSimulation& sim) {
    in.wrecks = {};
    if (!sim.drag()) return;
    for (size_t p = 0; p < (std::min)(sim.humans(), in.wrecks.size()); ++p)
        in.wrecks[p] = {sim.racer(p).vehicle->engine_blown(), sim.drag()->car(p).totaled};
}

}  // namespace

void add_sound_event(audio::RaceSoundInput& in, const RaceEvent& event) {
    if (event.type == RaceEventType::Countdown) in.countdown = event.value;
    if (event.type == RaceEventType::Go) in.go = true;
}

bool plane_heard(const RaceSimulation& sim) {
    return sim.plane() && sim.plane()->can_start() && !sim.drag() && !sim.drift();
}

void fill_sound_input(audio::RaceSoundInput& in, RaceSimulation& sim) {
    const Vehicle& v = *sim.racer(0).vehicle;
    in.speed = v.speed();
    in.race_time = sim.race().race_time();
    for (int k = 0; k < 4; ++k) {
        const WheelState& w = v.wheel(k);
        audio::WheelSound& s = in.wheels[static_cast<size_t>(k)];
        s.grounded = w.grounded;
        s.left = w.left;
        s.front = w.front;
        s.surface = w.surface;
        s.slip_long = w.sliding ? w.slip_speed : 0.0f;
        s.slip_side = w.sliding ? v.speed() * std::sin(w.slip_angle) : 0.0f;
        s.grip_use = w.grip_use;
        const float travel = v.info().suspension[w.front ? 0 : 1].max_travel;
        s.compression = travel > 0 ? std::clamp(std::fabs(w.compression) / travel, 0.0f, 1.0f) : 0.0f;
    }
    fill_bottom_out(in, v);
    const VehicleControls& controls = sim.racer(0).last_controls;
    in.braking = (std::max)(controls.brake, controls.handbrake);
    in.shifting = v.shifting();
    in.nitrous = v.nitrous_on();
    in.train.reset();
    if (const Train* train = sim.train(); train && train->started()) {
        in.train = place_of(train->parts().front().frame);
    }
    in.plane.reset();
    if (plane_heard(sim)) in.plane = place_of(sim.plane()->frame());
    fill_wrecks(in, sim);
    in.prop_hits.clear();
    for (const PropHit& hit : sim.take_prop_hits())
        in.prop_hits.push_back({static_cast<int>(hit.car), static_cast<int>(hit.prop), hit.smack_type, hit.point,
                                hit.speed, hit.car < sim.humans(), hit.car_speed});
}

std::vector<audio::EngineCar> engine_cars(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types) {
    constexpr size_t kEnginePath = 2;  // UpgradeSpec::level
    std::vector<audio::EngineCar> out;
    for (size_t i = 0; i < sim.racer_count(); ++i) {
        const SimRacer& r = sim.racer(i);
        audio::EngineCar car;
        car.level = std::clamp(r.upgrades.level[kEnginePath], 0, 3);
        if (const CarTypeInfo* type = find_type(types, r.car)) {
            car.family = (std::max)(0, audio::engine_family_for_car(type->index));
            car.info = type->engine_sound[static_cast<size_t>(car.level)];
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
        car.drive = {};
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

audio::RaceSoundCar player_sound_car(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types) {
    constexpr size_t kEnginePath = 2, kTurboPath = 3, kTyrePath = 7;  // UpgradeSpec::level
    const SimRacer& player = sim.racer(0);
    const auto& turbo = player.vehicle->info().engine.turbo;
    audio::RaceSoundCar car;
    car.engine_level = std::clamp(player.upgrades.level[kEnginePath], 0, 3);
    car.tyre_level = std::clamp(player.upgrades.level[kTyrePath], 0, 3);
    car.drift = sim.drift() != nullptr;
    car.turbo.peak = *std::max_element(turbo.begin(), turbo.end());
    if (const CarTypeInfo* type = find_type(types, player.car)) {
        const EngineSoundInfo& engine = type->engine_sound[static_cast<size_t>(car.engine_level)];
        car.turbo.info = type->turbo_sound[static_cast<size_t>(std::clamp(player.upgrades.level[kTurboPath], 0, 3))];
        car.turbo.side = {engine.view_angle, engine.hood_view_angle};
        car.nitrous_volume = engine.nitrous_volume;
    }
    return car;
}

std::vector<bool> large_traffic(const RaceSimulation& sim, const std::vector<CarTypeInfo>& types) {
    std::vector<bool> out;
    if (!sim.traffic()) return out;
    for (const TrafficKind& kind : sim.traffic()->kinds()) {
        const CarTypeInfo* type = find_type(types, kind.car);
        out.push_back(type && has_large_horn(type->index));
    }
    return out;
}

void fill_sound_scene(audio::RaceSoundInput& in, const RaceSimulation& sim, const audio::EngineFrame& engines,
                      const std::vector<bool>& large_kinds) {
    constexpr float kFarAway = 1e6f;  // a parked car is not on the road
    const Vehicle& player = *sim.racer(0).vehicle;
    const EngineInfo& e = player.info().engine;
    const audio::EngineDrive& drive = engines.cars.at(0).drive;
    in.rpm = drive.rpm;
    in.rpm_share = std::clamp((player.rpm() - e.idle_rpm) / (std::max)(1.0f, e.max_rpm - e.idle_rpm), 0.0f, 1.0f);
    in.throttle = drive.throttle;
    in.load = drive.torque;
    in.gear = drive.gear;
    in.hood = engines.view == audio::EngineView::Hood;
    in.position = player.position();
    in.velocity = player.velocity();
    in.forward = player.forward();
    in.ear = engines.ear;
    in.look = engines.look;
    in.traffic.clear();
    const Traffic* traffic = sim.traffic();
    for (size_t i = 0; traffic && i < traffic->size(); ++i) {
        const TrafficCar& car = traffic->car(i);
        const bool large = large_kinds.at(static_cast<size_t>(car.kind));
        if (traffic->visible(i))
            in.traffic.push_back({car.vehicle->position(), car.vehicle->velocity(), large});
        else
            in.traffic.push_back({{kFarAway, kFarAway, 0}, {}, large});
    }
}

void fill_tunnel(audio::RaceSoundInput& in, audio::EngineFrame& engines, const std::vector<TrackZone>& zones) {
    in.tunnel = audio::find_tunnel(zones, in.position, in.look);
    engines.tunnel = in.tunnel;
}

std::vector<SoundSphere> sound_spheres(const TrackData& track, SoundSphere::Direction direction) {
    const auto bit = static_cast<uint32_t>(direction);
    std::vector<SoundSphere> out;
    std::copy_if(track.sound_spheres.begin(), track.sound_spheres.end(), std::back_inserter(out),
                 [&](const SoundSphere& s) { return (s.directions & bit) != 0; });
    return out;
}

}  // namespace nfsu::app
