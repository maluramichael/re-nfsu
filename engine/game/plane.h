#pragma once
// The plane beside track 1004. It stands still until a car comes near and then flies once. Nothing touches it: the
// original gives it no collision shape. Speed.exe 1.4: start 0x4281e0, step of its clip 0x47b290. docs/module-plane.md.
#include <optional>
#include <string>

#include "assets/plane.h"

namespace nfsu {

class Plane {
public:
    explicit Plane(PlaneData data);

    // A car near a player, any one can start the plane.
    void watch(const Vec3& car, bool reverse);
    void step(double dt);

    uint32_t model() const { return data_.model; }  // hash of the solid
    const Mat4& frame() const { return frame_; }    // place in the world
    bool started() const { return started_; }
    // Whether anything on this track can start it.
    bool can_start() const { return !data_.triggers.empty(); }

private:
    PlaneData data_;
    Mat4 frame_;
    double clip_frame_ = 0;
    bool started_ = false;
};

// Nothing on a track without the plane.
[[nodiscard]] std::optional<Plane> load_plane_of_track(const std::string& data_dir, const ChunkFile& trackb);

}  // namespace nfsu
