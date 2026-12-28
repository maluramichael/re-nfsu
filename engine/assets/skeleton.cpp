#include "assets/skeleton.h"

#include <stdexcept>

#include "assets/eagl_object.h"
#include "core/hash.h"

namespace nfsu {
namespace {

constexpr uint32_t kSkeletonChunk = 0xe34009;
constexpr std::string_view kSkeletonSymbol = "__Skeleton:::";
constexpr size_t kFirstBone = 0x10, kBoneSize = 0x70;
// The files hold the rest pose in centimetres, the clips and the models are in metres.
constexpr float kMetresPerUnit = 0.01f;

// Row vectors, as 0x627d80 builds it.
Mat4 bone_matrix(const float* channels) {
    const float* s = channels + pose_channel::kScale;
    const float* q = channels + pose_channel::kRotation;
    const float* t = channels + pose_channel::kTranslation;
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    Mat4 m;
    m.m[0][0] = (1 - 2 * (y * y + z * z)) * s[0];
    m.m[0][1] = 2 * (x * y + z * w) * s[0];
    m.m[0][2] = 2 * (x * z - y * w) * s[0];
    m.m[1][0] = 2 * (x * y - z * w) * s[1];
    m.m[1][1] = (1 - 2 * (x * x + z * z)) * s[1];
    m.m[1][2] = 2 * (y * z + x * w) * s[1];
    m.m[2][0] = 2 * (x * z + y * w) * s[2];
    m.m[2][1] = 2 * (y * z - x * w) * s[2];
    m.m[2][2] = (1 - 2 * (x * x + y * y)) * s[2];
    for (int i = 0; i < 3; ++i) m.m[3][i] = t[i];
    m.m[3][3] = 1;
    return m;
}

Mat4 invert_rigid(const Mat4& m) {
    Mat4 r = Mat4::identity();
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            r.m[i][j] = m.m[j][i];
            r.m[3][i] -= m.m[3][j] * m.m[i][j];
        }
    }
    return r;
}

Skeleton read_skeleton(const EaglObject& object, const std::string& file) {
    const EaglObject::Symbol* symbol = object.find(kSkeletonSymbol);
    if (!symbol) throw std::runtime_error(file + ": skeleton without its symbol");
    if (symbol->value > object.data().size) throw std::runtime_error(file + ": skeleton outside of its data");
    const ByteView data = object.data().sub(symbol->value, object.data().size - symbol->value);
    const size_t count = data.read<uint32_t>(8);
    if (count > data.size / kBoneSize) throw std::runtime_error(file + ": skeleton with more bones than data");

    Skeleton s;
    s.name_hash = string_hash(std::string_view(symbol->name).substr(kSkeletonSymbol.size()));
    s.rest.resize(count * pose_channel::kPerBone);
    for (size_t i = 0; i < count; ++i) {
        const ByteView bone = data.sub(kFirstBone + i * kBoneSize, kBoneSize);
        const int parent = bone.read<int32_t>(0x0c);
        if (parent < -1 || parent >= int(i)) throw std::runtime_error(file + ": bone comes before its parent");
        s.parents.push_back(parent);
        float* channels = &s.rest[i * pose_channel::kPerBone];
        for (size_t k = 0; k < 3; ++k) {
            channels[pose_channel::kScale + k] = bone.read<float>(k * 4);
            channels[pose_channel::kTranslation + k] = bone.read<float>(0x20 + k * 4) * kMetresPerUnit;
        }
        for (size_t k = 0; k < 4; ++k) channels[pose_channel::kRotation + k] = bone.read<float>(0x10 + k * 4);
    }
    // The original has these as tables in the executable (0x6fc5f8..0x6ff4f8, chosen in 0x47b3d0). They are the
    // inverse of the rest pose, except for the neck of Bip01 and the feet of Bip02 (docs/module-crowd.md).
    for (const Mat4& frame : bone_frames(s, s.rest)) s.inverse_rest.push_back(invert_rigid(frame));
    return s;
}

}  // namespace

std::vector<Skeleton> load_skeletons(const ChunkFile& file) {
    std::vector<Skeleton> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != kSkeletonChunk) return;
        out.push_back(read_skeleton(EaglObject(c.aligned_payload(file.bytes(), 0x10), file.name()), file.name()));
    });
    return out;
}

std::vector<Mat4> bone_frames(const Skeleton& skeleton, const Pose& pose) {
    if (pose.size() != skeleton.bone_count() * pose_channel::kPerBone)
        throw std::logic_error("bone_frames: the pose belongs to another skeleton");
    std::vector<Mat4> out;
    out.reserve(skeleton.bone_count());
    for (size_t i = 0; i < skeleton.bone_count(); ++i) {
        const Mat4 local = bone_matrix(&pose[i * pose_channel::kPerBone]);
        const int parent = skeleton.parents[i];
        out.push_back(parent < 0 ? local : local * out[size_t(parent)]);
    }
    return out;
}

std::vector<Mat4> skin_matrices(const Skeleton& skeleton, const std::vector<Mat4>& frames) {
    std::vector<Mat4> out;
    out.reserve(frames.size());
    for (size_t i = 0; i < frames.size(); ++i) out.push_back(skeleton.inverse_rest[i] * frames[i]);
    return out;
}

}  // namespace nfsu
