#pragma once
// Camera and cars of the scene before the countdown and of the one after the race. Before it a camera moves around the
// start line while the cars roll to their places on the grid, after it they gather at the finish line.
// Speed.exe 1.4: camera 0x48e210, 0x48e490, 0x48e7b0, cars 0x47c310, 0x47c580, scene after the race 0x47f680, 0x47f8c0.
// docs/module-crowd.md, "Camera and cars".
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

#include "assets/animation_clip.h"
#include "assets/skeleton.h"
#include "physics/ground.h"
#include "scene/camera_view.h"
#include "scene/crowd.h"

namespace nfsu {

class ScenePlayback {
public:
    static constexpr size_t kMostCars = 4;

    struct Car {
        Vec3 position;  // on the plane of the start line, the caller puts the car on the ground
        float heading = 0;
        float steer = 0;   // of the front wheels, rad
        float rolled = 0;  // metres since the scene began, backwards is negative
    };

    // Null if a start scene has no part before the countdown (2338, "DDay start"). Throws if a camera clip is missing.
    // ground has to outlive the scene.
    static std::unique_ptr<ScenePlayback> create(const Crowd::Parts& parts, const Mat4& place,
                                                 const GroundSource& ground);

    void update(double dt);

    double seconds() const { return seconds_; }
    double length() const { return length_; }  // until the countdown, infinite after a race
    bool over() const { return seconds_ >= length_; }
    const CameraView& camera() const { return camera_; }
    size_t shot() const { return shot_; }  // which cut of the camera runs
    // place: 0 = first place of the grid, after a race the first car of the scene. Null if the scene moves no car
    // there.
    const Car* car(size_t place) const;

private:
    struct Track {
        AnimationClip translation, rotation;
    };
    struct Cut {
        Track track;
        AnimationClip lens;
    };
    struct RollingCar {
        Track track;
        Car now;
    };

    ScenePlayback(Skeleton root, const Mat4& place, const GroundSource& ground);
    Mat4 frame_at(const Track& track, double frame);  // of the moved bone in the world, leaves its pose in pose_
    void place_camera(double dt);
    void place_car(RollingCar& car);

    Skeleton root_;
    Mat4 place_;
    const GroundSource& ground_;
    std::vector<Cut> cuts_;
    std::array<std::unique_ptr<RollingCar>, kMostCars> cars_;
    Pose pose_;
    CameraView camera_;
    size_t shot_ = 0;
    double seconds_ = 0, length_ = 0;
    float ground_height_ = 0;  // below the camera, smoothed
};

}  // namespace nfsu
