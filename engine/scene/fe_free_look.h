#pragma once
// Free look of the front end camera: the player turns it around the car with the mouse. In Speed.exe 1.4 0x4b0c00 reads
// the mouse and 0x4870c0 moves the camera (state 3). docs/frontend/mouse.md, "Turning the car".
#include "scene/fe_scene.h"

namespace nfsu {

// The camera after the mouse was dragged by dx, dy points of the menu screen (640 x 480, y down).
FeCameraParams fe_camera_turned(const FeCameraParams& camera, float dx, float dy);
// Free look knows only two angles. All else goes back to the standard view within one time (0x487f50).
FeCameraParams fe_camera_settled(const FeCameraParams& camera, float dt);

}  // namespace nfsu
