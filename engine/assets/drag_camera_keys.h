#pragma once
// The drag cameras of a track: chunk 0x3b200 in TRACKB<id>.lzc (Speed.exe 1.4: loader 0x483080, parser 0x482f00).
// Only 1201 and 1210 have keys, the same nine. The other tracks carry an empty chunk.
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// A key (0x4c bytes) holds from its distance on the route to that of the next one. The camera goes from the first value
// of each pair to the second on the way.
struct DragCameraKey {
    int type = 0;                // +0: below 2 and 0x11 = the normal camera (0x42fc00), 0x15 in the files
    bool take_over = false;      // +1: glide from the camera before instead of a cut
    bool eye_curve = false;      // +2: cubic instead of linear
    bool target_curve = false;   // +3
    bool eye_on_car = false;     // +4: in the frame of the car (ahead, left, up), else in the world
    bool target_on_car = false;  // +5
    float distance = 0;          // +8, m on the route
    Vec3 eye[2];                 // +0xc
    Vec3 target[2];              // +0x24
    float focal[2] = {};         // +0x3c, mm
    float near_plane[2] = {};    // +0x44, m

    bool own_camera() const { return type >= 2 && type != 0x11; }
};

// Empty when the track has no drag cameras. Throws for a file with another layout.
std::vector<DragCameraKey> load_drag_camera_keys(const ChunkFile& trackb);

}  // namespace nfsu
