#include "scene/drag_camera.h"

#include <cmath>
#include <cstddef>
#include <utility>

#include "scene/camera_frame.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

constexpr float kLookSeconds = 0.2f;        // 0x6b6f6c
constexpr float kHalfFilm = 1.33f * 12.0f;  // mm, 0x6b6c9c * 0x6b6ca0
constexpr float kTakeOverSeconds = 1.0f;    // duration of the axes that carry the old camera over (0x48ce30)

// 0x48ce30: field of view of a focal length, 65536 = 360 degrees.
float fov_of(float focal) {
    return float((camera::atan2_16(focal, kHalfFilm) & 0x7fff) << 1);
}

}  // namespace

template <typename T>
T DragCamera::Ramp<T>::curve(float u) const {
    const T way = to - from;
    const T a = from_rate + to_rate - way * 2.0f;
    const T b = way * 3.0f - to_rate - from_rate * 2.0f;
    return ((a * u + b) * u + from_rate) * u + from;
}

DragCamera::DragCamera(std::vector<DragCameraKey> keys, float route_length)
    : keys_(std::move(keys)), route_length_(route_length) {
    for (CubicAxis* a : {&look_.x, &look_.y, &look_.z}) a->duration = kLookSeconds;
}

// 0x480230: the last key that lies behind the car, the first one also before it.
int DragCamera::key_at(float distance) const {
    int i = int(keys_.size()) - 1;
    while (i > 0 && keys_[size_t(i)].distance > distance) --i;
    return i;
}

void DragCamera::start_key(const DragCameraKey& key) {
    eye_ = {key.eye[0], key.eye[1], {}, {}};
    target_ = {key.target[0], key.target[1], {}, {}};
    fov_ = {fov_of(key.focal[0]), fov_of(key.focal[1]), 0, 0};
    near_plane_ = {key.near_plane[0], key.near_plane[1], 0, 0};
}

// 0x483e30, 0x483ea0, 0x483fb0: the end of the key next to the car is where the old camera is now.
void DragCamera::take_over(const DragCameraKey& key, const ChaseTarget& car, const CameraHandover& before,
                           bool at_end) {
    const CameraFrame frame = CameraFrame::along(look_.value(), car.position);
    const auto carry = [&](Ramp<Vec3>& ramp, bool on_car, Vec3 now, Vec3 velocity) {
        (at_end ? ramp.to : ramp.from) = on_car ? frame.to_local(now) : now;
        const Vec3 rate = on_car ? frame.turned_in(velocity - car.velocity) : velocity;
        (at_end ? ramp.to_rate : ramp.from_rate) = rate * kTakeOverSeconds;
    };
    carry(eye_, key.eye_on_car, before.eye, before.eye_velocity);
    carry(target_, key.target_on_car, before.target, before.target_velocity);
    (at_end ? fov_.to : fov_.from) = before.fov;
}

bool DragCamera::update(const ChaseTarget& car, float dt, const CameraHandover& before) {
    const int index = key_at(car.route_distance);
    if (index < 0 || !keys_[size_t(index)].own_camera()) {
        leave();
        return false;
    }
    const DragCameraKey& key = keys_[size_t(index)];
    const float start = key.distance;
    const float end = size_t(index) + 1 < keys_.size() ? keys_[size_t(index) + 1].distance : route_length_;
    const float u = (car.route_distance - start) / (end - start);

    look_.set_target(travel_direction(car));
    if (key_ < 0) look_.snap();
    if (key_ != index) {
        start_key(key);
        if (key.take_over) {
            CameraHandover now = before;
            now.eye = before.eye + before.eye_velocity * dt;
            now.target = before.target + before.target_velocity * dt;
            take_over(key, car, now, u > 0.5f);
        }
        key_ = index;
    }
    look_.step(dt);

    const CameraFrame frame = CameraFrame::along(look_.value(), car.position);
    const Vec3 eye = key.eye_curve ? eye_.curve(u) : eye_.line(u);
    const Vec3 target = key.target_curve ? target_.curve(u) : target_.line(u);
    view_.eye = key.eye_on_car ? frame.to_world(eye) : eye;
    view_.target = key.target_on_car ? frame.to_world(target) : target;
    view_.fov = static_cast<uint16_t>(camera::ftol(fov_.curve(u)));
    view_.near_plane = near_plane_.curve(u);
    view_.view = Mat4::look_at(view_.eye, view_.target, view_.up);
    return true;
}

}  // namespace nfsu
