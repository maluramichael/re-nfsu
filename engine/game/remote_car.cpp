#include "game/remote_car.h"

#include <algorithm>
#include <cmath>

namespace nfsu {
namespace {

// Speed.exe 1.4
constexpr float kSilence = 4.0f;          // s without a message until the inputs are let go, 0x6b79b4
constexpr float kWearOff = 0.1f;          // of the difference per step, 0x6b79b8
constexpr float kBumpImpulse = 1.0f;      // a weaker push is not worth it, 0x700a58
constexpr float kDeafPerAge = 1.05f;      // 0x6b79bc
constexpr float kLongestDeafness = 1.0f;  // s, 0x6b79c4
// Our own: further away than this the car jumps, for example because its owner was put back on the route.
constexpr float kJump = 10.0f;        // m
constexpr float kSmallestCos = 0.7f;  // of the angle between both directions

}  // namespace

void RemoteCar::keep_shown(Vehicle& car, const VehicleMotion& shown) {
    const VehicleMotion real = car.motion();
    shift_ = real.position - shown.position;
    turn_ = (cross(shown.forward, real.forward) + cross(shown.left, real.left) +
             cross(cross(shown.forward, shown.left), cross(real.forward, real.left))) *
            0.5f;
    if (dot(shift_, shift_) > kJump * kJump || dot(shown.forward, real.forward) < kSmallestCos) {
        shift_ = turn_ = {};
        return;
    }
    car.set_pose(shown.position, shown.forward, shown.left);
}

void RemoteCar::before_step(Vehicle& car, float step) {
    deaf_for_ = (std::max)(deaf_for_ - step, 0.0f);
    silent_for_ += step;
    if (silent_for_ > kSilence) controls_ = {};
    if (dot(shift_, shift_) + dot(turn_, turn_) < 1e-8f) return;
    const VehicleMotion now = car.motion();
    const Vec3 turn = turn_ * kWearOff;
    Vec3 forward = now.forward + cross(turn, now.forward);
    Vec3 left = now.left + cross(turn, now.left);
    if (square_axes(forward, left)) car.set_pose(now.position + shift_ * kWearOff, forward, left);
    shift_ = shift_ * (1 - kWearOff);
    turn_ = turn_ * (1 - kWearOff);
}

void RemoteCar::bumped(float impulse) {
    if (impulse > kBumpImpulse && deaf_for_ <= 0) deaf_for_ = (std::min)(age_ * kDeafPerAge, kLongestDeafness);
}

}  // namespace nfsu
