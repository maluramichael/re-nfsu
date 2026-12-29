#include "scene/scene_playback.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

#include "core/hash.h"
#include "scene/camera_math.h"

namespace nfsu {
namespace {

constexpr double kCameraFramesPerSecond = 30;  // 0x6ffdbc
constexpr double kCarFramesPerSecond = 15;     // the same, times the speed 0.5 of the car clips
constexpr double kSteerAhead = 1.0;            // s, 0x6b7054: the front wheels point where the car heads by then
constexpr float kFilmWidth = 36.01f;           // mm, 0x6b6f74
constexpr float kShortestLens = 1.0f;          // mm, a clip without a focal length has the scale 1
constexpr float kProbeHeight = 1.0f;           // m above the start line, where the search for the ground begins
// The original goes 0.03 (0x6b6f78) of the way to the new ground height per picture. Here the same per 1/60 s, so that
// it does not depend on the frame rate (the rate is a guess).
constexpr double kGroundShare = 0.03, kGroundRate = 60;
constexpr size_t kMovedBone = 1;

const AnimationClip* find_clip(const std::vector<AnimationClip>& clips, uint32_t hash) {
    const auto it = std::find_if(clips.begin(), clips.end(), [&](const auto& c) { return c.name_hash == hash; });
    return it == clips.end() || it->frames == 0 ? nullptr : &*it;
}

const AnimationClip& camera_clip(const Crowd::Parts& parts, uint32_t hash) {
    if (const AnimationClip* clip = find_clip(parts.clips, hash)) return *clip;
    throw std::runtime_error("scene " + std::to_string(parts.scene.id) + " without its camera clip");
}

Vec3 row(const Mat4& m, int i) {
    return {m.m[i][0], m.m[i][1], m.m[i][2]};
}

float heading_of(const Mat4& m) {
    return std::atan2(m.m[0][1], m.m[0][0]);
}

float turn_between(float from, float to) {
    return std::remainder(to - from, 2 * camera::kPi);
}

}  // namespace

ScenePlayback::ScenePlayback(Skeleton root, const Mat4& place, const GroundSource& ground)
    : root_(std::move(root)), place_(place), ground_(ground) {}

std::unique_ptr<ScenePlayback> ScenePlayback::create(const Crowd::Parts& parts, const Mat4& place,
                                                     const GroundSource& ground) {
    const RaceScene& head = parts.scene;
    if (head.cuts.empty() || (!head.after_race && head.countdown_frame <= 0)) return nullptr;
    const auto root = std::find_if(parts.skeletons.begin(), parts.skeletons.end(),
                                   [](const Skeleton& s) { return s.name_hash == string_hash("ROOT"); });
    if (root == parts.skeletons.end() || root->bone_count() <= kMovedBone)
        throw std::runtime_error("no skeleton for the camera of the scene");

    std::unique_ptr<ScenePlayback> scene(new ScenePlayback(*root, place, ground));
    // After a race 0x47f8c0 goes back to frame +0x78 at the end of the cuts. In all scenes the camera has come to rest
    // by then, so here it stays on its last picture.
    scene->length_ =
        head.after_race ? std::numeric_limits<double>::infinity() : head.countdown_frame / kCameraFramesPerSecond;
    for (const CameraCut& cut : head.cuts)
        scene->cuts_.push_back(
            {{camera_clip(parts, cut.translation), camera_clip(parts, cut.rotation)}, camera_clip(parts, cut.lens)});
    for (size_t i = 0; i < kMostCars; ++i) {
        const std::string name = "ZPM_Car" + std::to_string(i + 1);
        const AnimationClip* translation = find_clip(parts.clips, string_hash(name + "_t"));
        const AnimationClip* rotation = find_clip(parts.clips, string_hash(name + "_q"));
        if (!translation || !rotation) continue;
        RollingCar car{{*translation, *rotation}, {}};
        car.now.position = row(scene->frame_at(car.track, 0), 3);
        scene->cars_[i] = std::make_unique<RollingCar>(std::move(car));
    }
    scene->ground_height_ = place.m[3][2];
    GroundHit hit;
    const Vec3 eye = row(scene->frame_at(scene->cuts_.front().track, 0), 3);
    if (ground.query({eye.x, eye.y, place.m[3][2] + kProbeHeight}, hit)) scene->ground_height_ = hit.height;
    scene->update(0);
    return scene;
}

const ScenePlayback::Car* ScenePlayback::car(size_t place) const {
    return place < cars_.size() && cars_[place] ? &cars_[place]->now : nullptr;
}

void ScenePlayback::update(double dt) {
    seconds_ = std::min(seconds_ + dt, length_);
    place_camera(dt);
    for (const std::unique_ptr<RollingCar>& car : cars_)
        if (car) place_car(*car);
}

Mat4 ScenePlayback::frame_at(const Track& track, double frame) {
    pose_ = root_.rest;
    track.translation.sample(frame, pose_);
    track.rotation.sample(frame, pose_);
    return bone_frames(root_, pose_)[kMovedBone] * place_;
}

void ScenePlayback::place_camera(double dt) {
    double frame = seconds_ * kCameraFramesPerSecond;
    shot_ = 0;
    for (; shot_ + 1 < cuts_.size() && frame >= double(cuts_[shot_].track.translation.frames); ++shot_)
        frame -= double(cuts_[shot_].track.translation.frames);
    const Cut& cut = cuts_[shot_];
    const Mat4 m = frame_at(cut.track, frame);

    camera_.eye = row(m, 3);
    GroundHit hit;
    if (ground_.query({camera_.eye.x, camera_.eye.y, place_.m[3][2] + kProbeHeight}, hit))
        ground_height_ += (hit.height - ground_height_) * float(1 - std::pow(1 - kGroundShare, dt * kGroundRate));
    camera_.eye.z += ground_height_ - place_.m[3][2];
    camera_.target = camera_.eye - normalize(row(m, 2));
    camera_.up = normalize(row(m, 1));
    camera_.view = Mat4::look_at(camera_.eye, camera_.target, camera_.up);

    cut.lens.sample(frame, pose_);
    const float focal_length = pose_[kMovedBone * pose_channel::kPerBone + pose_channel::kScale];
    if (focal_length > kShortestLens) camera_.fov = uint16_t(2 * camera::atan2_16(2 * focal_length, kFilmWidth));
}

void ScenePlayback::place_car(RollingCar& car) {
    const Mat4 m = frame_at(car.track, seconds_ * kCarFramesPerSecond);
    const Vec3 before = car.now.position;
    car.now.position = row(m, 3);
    car.now.heading = heading_of(m);
    car.now.rolled += dot(car.now.position - before, normalize(row(m, 0)));
    const float ahead = heading_of(frame_at(car.track, (seconds_ + kSteerAhead) * kCarFramesPerSecond));
    car.now.steer = turn_between(car.now.heading, ahead);
}

}  // namespace nfsu
