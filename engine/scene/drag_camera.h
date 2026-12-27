#pragma once
// The drag cameras (Speed.exe 1.4: selection 0x42fc00, mover type 0x14 with ctor 0x48c990, SetDesired 0x48ce30, Update
// 0x48d3b0). A key of the track says from which distance on the route which camera shows the car (assets/
// drag_camera_keys). In the released game they never run: the switch [0x700b5c] is 1 from the start and nothing ever
// clears it, although the pause menu offers "Drag Cameras". So here they are an option, off as in the original.
// Left out because no key of the game uses it: tangents between two keys of type 0x14 (0x480310) and the check against
// walls (+7).
#include <vector>

#include "assets/drag_camera_keys.h"
#include "scene/camera_cubic.h"
#include "scene/camera_cubic_mover.h"
#include "scene/camera_target.h"
#include "scene/camera_view.h"

namespace nfsu {

class DragCamera {
public:
    DragCamera(std::vector<DragCameraKey> keys, float route_length);

    // Next frame. false: here the normal camera shows the race. before: the picture up to now, for a key that takes
    // over.
    bool update(const ChaseTarget& car, float dt, const CameraHandover& before);
    const CameraView& view() const { return view_; }
    // Another camera is on: the next key starts anew.
    void leave() { key_ = -1; }

private:
    // A value on its way from one end of the key to the other, u = 0..1. Rates are per u.
    template <typename T>
    struct Ramp {
        T from{}, to{}, from_rate{}, to_rate{};
        T curve(float u) const;
        T line(float u) const { return from * (1.0f - u) + to * u; }
    };

    int key_at(float distance) const;
    void start_key(const DragCameraKey& key);
    void take_over(const DragCameraKey& key, const ChaseTarget& car, float dt, const CameraHandover& before,
                   bool at_end);

    std::vector<DragCameraKey> keys_;
    float route_length_ = 0;
    int key_ = -1;  // running now, -1 = none

    CubicVec3 look_;  // mover+0x3c
    Ramp<Vec3> eye_, target_;
    Ramp<float> fov_, near_plane_;
    CameraView view_;
};

}  // namespace nfsu
