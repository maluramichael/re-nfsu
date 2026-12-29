// -mode race, the scene before the countdown (scene/scene_playback.h): the original shows it in race state 3 (0x423280)
// and starts the countdown at its end or with the skip key (0x434b50). At the end the cars go to the grid (0x47c9e0).
#include <cmath>
#include <utility>

#include "core/log.h"
#include "race_mode.h"
#include "scene_util.h"

namespace nfsu::app {

void RaceSession::begin_start_scene(const Crowd::Parts& parts, const Mat4& place, const std::vector<int>& positions) {
    try {
        scene_ = ScenePlayback::create(parts, place, sim_->collision());
    } catch (const std::exception& e) {
        log_line("Race: no start scene (%s)", e.what());
    }
    if (!scene_) return;
    std::vector<size_t> places;
    places.reserve(positions.size());
    for (const int position : positions) places.push_back(size_t(position - 1));
    add_scene_cars(places);
    log_line("Race: start scene runs %.1f s before the countdown", scene_->length());
}

void RaceSession::add_scene_cars(const std::vector<size_t>& places) {
    for (size_t k = 0; k < sim_->racer_count(); ++k) {
        // Named: the analyzer of clang-tidy on Windows takes one made inside the braces for a leak.
        auto vehicle = std::make_unique<Vehicle>(sim_->racer(k).vehicle->info(), sim_->collision());
        scene_cars_.push_back({std::move(vehicle), scene_->car(places[k])});
    }
    place_scene_cars();
}

void RaceSession::place_scene_cars() {
    for (size_t k = 0; k < scene_cars_.size(); ++k) {
        const SceneCar& car = scene_cars_[k];
        const Vehicle& on_grid = *sim_->racer(k).vehicle;
        if (car.moved)
            car.vehicle->reset(car.moved->position, car.moved->heading);
        else
            car.vehicle->set_pose(on_grid.position(), on_grid.forward(), on_grid.left());
    }
}

// One frame of the scene before or after the race.
void RaceSession::play_scene(float dt) {
    const size_t shot = scene_->shot();
    scene_->update(dt);
    clock_ += dt;
    if (scene_->over()) return;
    place_scene_cars();
    update_crowd();
    collect_fx_cars();
    fx::RaceEffects& fx = *views_[0].fx;
    if (scene_->shot() != shot) fx.camera_cut();
    fx.update(dt, fx_cars_, scene_->camera().eye, scene_->camera().view);
}

void RaceSession::update_start_scene(float dt) {
    play_scene(dt);
    if (scene_->over())
        end_start_scene();
    else
        play_sounds({}, dt);
}

void RaceSession::end_start_scene() {
    log_line("Race: start scene ends after %.1f s", scene_->seconds());
    scene_.reset();
    scene_cars_.clear();
    countdown_begin_ = clock_;
    collect_fx_cars();
    for (size_t p = 0; p < players_; ++p) {
        views_[p].fx->camera_cut();
        views_[p].fx->update(0, fx_cars_, views_[p].chase->eye(), views_[p].chase->view());  // forgets the stand-ins
    }
    update_crowd();
    update_hud(0);
}

// 0x524240: through the scene and the countdown, whether the scene plays or not.
void RaceSession::rev_engines(float dt) {
    if (start_revs_.empty()) return;
    constexpr float kDigits = 3;
    float until_go = kDigits * sim_->race().config().countdown_step;
    until_go += float(scene_ ? scene_->length() - scene_->seconds() : countdown_begin_ - clock_);
    for (size_t i = 0; i < start_revs_.size(); ++i) {
        audio::EngineDrive& drive = engines_.cars[players_ + i].drive;
        drive = start_revs_[i].update(drive, until_go, dt);
    }
    if (until_go <= 0) start_revs_.clear();
}

const Vehicle& RaceSession::shown_vehicle(size_t racer) const {
    return scene_cars_.empty() ? *sim_->racer(racer).vehicle : *scene_cars_[racer].vehicle;
}

// A car that is out of the race comes back for the scene after it.
bool RaceSession::car_shown(size_t racer) const {
    return sim_->car_visible(racer) || (!scene_cars_.empty() && scene_cars_[racer].moved);
}

CarPose RaceSession::shown_pose(size_t racer) const {
    const Vehicle& vehicle = shown_vehicle(racer);
    CarPose pose = car_pose_of(vehicle);
    if (scene_cars_.empty() || !scene_cars_[racer].moved) return pose;
    const ScenePlayback::Car& moved = *scene_cars_[racer].moved;
    for (size_t i = 0; i < pose.wheels.size(); ++i) {
        const bool front = i < 2;
        if (front) pose.wheels[i].steer = moved.steer;
        pose.wheels[i].spin = moved.rolled / vehicle.info().wheels[i].radius;
    }
    return pose;
}

// 0x472950 leaves out the car the camera is in.
bool RaceSession::hides_camera(size_t racer) const {
    if (!scene_) return false;
    constexpr float kHalfLength = 2.2f, kHalfWidth = 0.95f, kHalfHeight = 0.7f;  // m, a usual car
    const Vehicle& car = shown_vehicle(racer);
    const Vec3 to_eye = scene_->camera().eye - car.position();
    return std::fabs(dot(to_eye, car.forward())) < kHalfLength && std::fabs(dot(to_eye, car.left())) < kHalfWidth &&
           std::fabs(dot(to_eye, car.up())) < kHalfHeight;
}

}  // namespace nfsu::app
