#include "game/plane.h"

#include <algorithm>
#include <utility>

#include "core/file.h"

namespace nfsu {

Plane::Plane(PlaneData data) : data_(std::move(data)), frame_(data_.way.place(0)) {}

void Plane::watch(const Vec3& car, bool reverse) {
    started_ = started_ || std::any_of(data_.triggers.begin(), data_.triggers.end(),
                                       [&](const ObjectTrigger& t) { return t.holds(car, reverse); });
}

void Plane::step(double dt) {
    if (!started_ || clip_frame_ >= data_.way.last_frame()) return;
    clip_frame_ = (std::min)(clip_frame_ + dt * data_.way.frames_per_second, data_.way.last_frame());
    frame_ = data_.way.place(clip_frame_);
}

std::optional<Plane> load_plane_of_track(const std::string& data_dir, const ChunkFile& trackb) {
    const std::optional<MovingObjectRecord> plane = find_plane(trackb);
    if (!plane) return std::nullopt;
    const ChunkFile ingameb = ChunkFile::load(path_join(path_join(data_dir, "Global"), "InGameB.lzc"));
    return Plane(load_plane(trackb, *plane, ingameb));
}

}  // namespace nfsu
