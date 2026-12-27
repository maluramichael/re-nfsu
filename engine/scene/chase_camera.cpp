#include "scene/chase_camera.h"

#include <cmath>
#include <utility>

#include "physics/ground.h"
#include "physics/track_collision.h"
#include "physics/vehicle.h"
#include "scene/camera_noise.h"

namespace nfsu {

ChaseTarget chase_target_of(const Vehicle& vehicle) {
    ChaseTarget t;
    t.position = vehicle.position();
    t.forward = vehicle.forward();
    t.left = vehicle.left();
    t.up = vehicle.up();
    t.velocity = vehicle.velocity();
    t.velocity_horizontal_only = false;  // seit dynamics ist velocity() die 3D-Geschwindigkeit des Körpers (car+0x70)
    t.speed = vehicle.speed();
    t.nitrous = vehicle.nitrous_on();
    int grounded = 0;
    for (int i = 0; i < 4; ++i) grounded += vehicle.wheel(i).grounded ? 1 : 0;
    t.wheels_on_ground = grounded;
    const CarInfo& info = vehicle.info();
    t.mass = info.mass;
    t.downforce = info.aero[0] + info.aero[1];
    for (size_t i = 0; i < 4; ++i) {
        const CarWheelInfo& w = info.wheels[i];
        t.wheel_bottoms[i] = {w.position.x, w.position.y, w.position.z - w.radius};
    }
    const float half_length = std::fabs(info.dimensions.x) * 0.5f;
    const float half_width = std::fabs(info.dimensions.y) * 0.5f;
    t.half_extent = half_length > half_width ? half_length : half_width;
    return t;
}

ChaseCamera::ChaseCamera(const CarInfo& car) : mover_(car) {}

void ChaseCamera::set_pov(int pov) {
    if (pov < 0 || pov > 4) pov = 0;
    mover_.set_pov(pov);
    for (int i = 0; i < 4; ++i)
        if (slots_[static_cast<size_t>(i)] == pov) slot_ = i;
}

void ChaseCamera::cycle_pov() {
    // 0x42e020: Platz der jetzigen Ansicht suchen (der letzte passende gewinnt), eins weiter, über 3 auf 0.
    int index = -1;
    for (int i = 0; i < 4; ++i)
        if (slots_[static_cast<size_t>(i)] == mover_.pov()) index = i;
    ++index;
    if (index > 3) index = 0;
    if (!fourth_slot_ && index == 3) index = 0;
    int code = slots_[static_cast<size_t>(index)];
    if (code > 5 || code < 0 || code == 3) code = 0;
    slot_ = index;
    mover_.set_pov(code);
}

void ChaseCamera::set_ground(const GroundSource* ground) {
    ground_ = ground;
    collision_ = dynamic_cast<const TrackCollision*>(ground);
}

void ChaseCamera::notify_vehicle_impact(float impulse) {
    if (have_last_ && jump_.on_vehicle_impact(impulse, last_, ground_, collision_)) {
        view_ = jump_.view();
        look_target_ = view_.target;
    }
}

void ChaseCamera::cut() {
    pending_cut_ = true;
}

void ChaseCamera::set_drag_camera(std::optional<DragCamera> camera) {
    drag_camera_ = std::move(camera);
}

Mat4 ChaseCamera::projection(float width, float height) const {
    return game_projection(view_.fov, width, height, view_.near_plane, view_.far_plane);
}

CameraHandover ChaseCamera::handover() const {
    CameraHandover h;
    h.eye = view_.eye;
    h.eye_velocity = eye_velocity_;
    h.target = view_.target;
    h.target_velocity = target_velocity_;
    h.fov = static_cast<float>(view_.fov);
    return h;
}

void ChaseCamera::take_over() {
    // Eigene Regel (#3993): Liegt das Auge unter dem Auto (überflogen), wird geschnitten statt übergeblendet. Der
    // Übergang zöge unter dem Auto durch, dort klappt der Mindestabstand das Auge senkrecht darüber.
    if (view_.eye.z < view_.target.z) {
        mover_.restart(std::nullopt);
        return;
    }
    mover_.restart(handover());
}

void ChaseCamera::follow(const ChaseTarget& car, float dt) {
    const bool drag = drag_camera_ && drag_camera_->update(car, dt, handover());
    if (drag) {
        view_ = drag_camera_->view();
    } else {
        if (drag_shown_) mover_.restart();  // 0x42fc00: back with a cut
        mover_.update(car, dt, collision_);
        view_ = mover_.view();
    }
    drag_shown_ = drag;
    // CubicCameraMover::Update 0x48c17c: ApplyCameraShake auf die fertige Ansicht.
    view_.view = shake_.apply(view_.view, time_scale());
    if (noise_)  // 0x48c1b0
        view_.view = apply_camera_noise(view_.view, {eye_velocity_, car.nitrous, clock_, view_.fov});
    // Blickachse der gedrehten Ansicht (Spalte 2 der Ansichtsmatrix) als Blickpunkt.
    const Vec3 d = view_.target - view_.eye;
    const float dist = std::sqrt(dot(d, d));
    const Vec3 axis = {view_.view.m[0][2], view_.view.m[1][2], view_.view.m[2][2]};
    look_target_ = view_.eye + axis * (dist > 1e-3f ? dist : 1.0f);
}

void ChaseCamera::drop_jump() {
    if (!jump_.active()) return;
    jump_.stop();
    if (!jump_fresh_) take_over();
    follow(last_, last_dt_);
    jump_shown_ = false;
    prev_eye_ = view_.eye;
    prev_target_ = view_.target;
}

// A cut: no special camera, a new follower without a handover (it jumps), acceleration from the start.
void ChaseCamera::start_over(ChaseTarget& car) {
    pending_cut_ = false;
    const int level = jump_.level();
    jump_ = JumpCamera{};
    jump_.set_level(level);
    jump_.set_road(road_);
    mover_.restart();
    car.acceleration = {};
    have_prev_ = false;
}

void ChaseCamera::update(const ChaseTarget& target, float dt) {
    ChaseTarget car = target;
    if (car.velocity_horizontal_only && have_last_ && dt > 0 && !pending_cut_)
        car.velocity.z = (car.position.z - last_.position.z) / dt;
    // car+0x80 wie 0x426930: (v - v_vorher) / dt, nur wenn dt > 0.
    if (!car.has_acceleration) {
        car.acceleration = (have_velocity_ && dt > 0) ? (car.velocity - last_velocity_) * (1.0f / dt) : Vec3{};
        car.has_acceleration = true;
    }
    last_velocity_ = car.velocity;
    have_velocity_ = true;
    if (car.surface < 0) {
        car.surface = 0;
        SurfaceHit hit;
        if (collision_ && collision_->surface_below(car.position, hit)) car.surface = hit.surface;
    }
    car.crashed = car.crashed || jump_.crashed();
    if (pending_cut_) start_over(car);

    clock_ += dt;
    // Stoß (0x575200 im Rennablauf 0x420fd2, Ablauf 0x574eb0).
    shake_.update(dt);
    shake_.on_acceleration(car.acceleration, jump_.mode() == JumpCamera::Landing, mover_.pov() == kPovBumper);

    const bool jump_was_active = jump_.active();
    const bool ended = jump_.update(car, dt, ground_, collision_);
    // 0x42ddc0 -> 0x42c670: neue Verfolgerkamera, die aus der Sprungansicht übernimmt (ab 20 m springt sie).
    if (ended || (jump_was_active && !jump_.active())) take_over();

    if (jump_.active()) {
        view_ = jump_.view();
        look_target_ = view_.target;
        if (drag_camera_) drag_camera_->leave();
        drag_shown_ = false;
    } else {
        follow(car, dt);
    }
    jump_fresh_ = jump_.active() && !jump_shown_;
    jump_shown_ = jump_.active();
    last_dt_ = dt;

    // Camera::SetCameraMatrix 0x47d070: Geschwindigkeit von Auge und Blickpunkt für Übernahmen.
    if (have_prev_ && dt > 0) {
        eye_velocity_ = (view_.eye - prev_eye_) * (1.0f / dt);
        target_velocity_ = (view_.target - prev_target_) * (1.0f / dt);
    }
    prev_eye_ = view_.eye;
    prev_target_ = view_.target;
    have_prev_ = true;
    last_ = car;
    have_last_ = true;
}

}  // namespace nfsu
