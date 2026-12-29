#pragma once
// The left or right side of the player's car, as the tyres and the road noise hear it.
#include <array>

#include "audio/sound_commands.h"
#include "core/math.h"

namespace nfsu::audio {

// Both wheels of a side together (0x52d010, 0x52d8b0).
struct SideWheels {
    SideWheels(const RaceSoundInput& in, bool left);
    // The one both wheels agree on, else the one before (0x52ce40).
    int surface_after(int before) const { return surfaces[0] == surfaces[1] ? surfaces[0] : before; }

    bool grounded = false;               // one of them at least
    float slip_long = 0, slip_side = 0;  // m/s, of those on the ground
    float grip_most = 0, grip_mean = 0;  // share of the grip in use, 0..1
    std::array<int, 2> surfaces{};
};

// Where the sounds of a side come from.
Vec3 side_place(const RaceSoundInput& in, bool left);

}  // namespace nfsu::audio
