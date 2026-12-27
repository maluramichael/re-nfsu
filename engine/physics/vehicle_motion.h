#pragma once
// How a car moves right now, enough to put the same car of another game into the same state (net races).
// Speed.exe 1.4 sends the same things in a position (0x4373d0): place, speed, turn, engine, gear and nitrous.
#include <array>

#include "core/math.h"

namespace nfsu {

struct VehicleMotion {
    Vec3 position;  // centre of mass, m
    Vec3 forward{1, 0, 0}, left{0, 1, 0};
    Vec3 velocity;                       // m/s
    Vec3 spin;                           // angular momentum, the same car makes the same turn rate of it
    std::array<float, 4> wheel_speed{};  // rad/s
    float rpm = 0;
    int gear = 0;  // -1 reverse, 0 neutral, 1..n
    bool nitrous = false;
};

// Unit vectors at a right angle out of two that are only nearly so. false if they are of no use.
[[nodiscard]] bool square_axes(Vec3& forward, Vec3& left);

}  // namespace nfsu
