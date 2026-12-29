#pragma once
// Skeletons of the people (Bip01..Bip07): chunk 0xe34009 in Global/INGAMEB.BUN, loaded by AnimSkeleton_Load 0x5a4de0
// (Speed.exe 1.4), and the matrices of their bones in a pose.
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// The original keeps a pose as 12 floats per bone, and a clip names its targets by their place in this list
// (0x628b30): scale xyz, one unused, rotation as quaternion xyzw, translation xyz (m), one unused.
namespace pose_channel {
constexpr size_t kScale = 0;
constexpr size_t kRotation = 4;
constexpr size_t kTranslation = 8;
constexpr size_t kPerBone = 12;
}  // namespace pose_channel

using Pose = std::vector<float>;

struct Skeleton {
    uint32_t name_hash = 0;    // string_hash of "Bip02"
    std::vector<int> parents;  // -1 for the root, a parent always comes before its children
    Pose rest;
    std::vector<Mat4> inverse_rest;  // object space of the model -> space of the bone

    size_t bone_count() const { return parents.size(); }
};

// Every skeleton of the file. Throws on broken data.
std::vector<Skeleton> load_skeletons(const ChunkFile& file);

// Matrix of one bone, row vectors, from its pose_channel::kPerBone channels (0x627d80).
Mat4 bone_matrix(const float* channels);

// Space of each bone -> space of the figure, in the pose (0x628b30).
std::vector<Mat4> bone_frames(const Skeleton& skeleton, const Pose& pose);

// What the vertices are multiplied with: out of the rest pose into the pose (0x47b3d0).
std::vector<Mat4> skin_matrices(const Skeleton& skeleton, const std::vector<Mat4>& frames);

}  // namespace nfsu
