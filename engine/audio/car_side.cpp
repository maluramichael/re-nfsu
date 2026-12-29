#include "audio/car_side.h"

#include <algorithm>

namespace nfsu::audio {

SideWheels::SideWheels(const RaceSoundInput& in, bool left) {
    size_t known = 0;
    for (const WheelSound& w : in.wheels) {
        if (w.left != left) continue;
        if (known < surfaces.size()) surfaces[known++] = w.surface;
        grip_most = (std::max)(grip_most, w.grip_use);
        grip_mean += w.grip_use / static_cast<float>(surfaces.size());
        if (!w.grounded) continue;
        grounded = true;
        slip_long += w.slip_long;
        slip_side += w.slip_side;
    }
}

Vec3 side_place(const RaceSoundInput& in, bool left) {
    constexpr float kBesideCar = 10;  // m from its centre of mass, 0x6f8154 (0x52db90)
    const Vec3 to_left{-in.forward.y, in.forward.x, 0};
    return in.position + to_left * (left ? kBesideCar : -kBesideCar);
}

}  // namespace nfsu::audio
