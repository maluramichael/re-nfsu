#include "assets/moving_object.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include "assets/skeleton.h"
#include "assets/sound_spheres.h"

namespace nfsu {
namespace {

constexpr uint32_t kObjectsChunk = 0x3b300;
constexpr size_t kObjectSize = 0xa0, kTriggerSize = 0x20;
constexpr double kClipRate = 30;  // frames per second at the speed 1 (0x47b290)

MovingObjectRecord read_record(ByteView r) {
    MovingObjectRecord out;
    out.kind = r.read<uint32_t>(0);
    out.name = r.read<uint32_t>(4);
    out.shape = r.read<uint32_t>(8);
    for (size_t i = 0; i < 16; ++i) out.origin.m[i / 4][i % 4] = r.read<float>(0x10 + i * 4);
    out.model = r.read<uint32_t>(0x50);
    out.place_clip = r.read<uint32_t>(0x80);
    out.rotation_clip = r.read<uint32_t>(0x84);
    if (const auto speed = r.read<float>(0x94); speed != 0) out.speed = speed;  // 0 means 1 (0x579750)
    return out;
}

// Calls use(row) for every row of this size in the chunks with this id.
template <typename Use>
void walk_rows(const ChunkFile& file, uint32_t id, size_t size, const Use& use) {
    file.walk([&](const Chunk& c, int) {
        if (c.id != id) return;
        const ByteView rows = c.aligned_payload(file.bytes(), 0x10);
        for (size_t at = 0; at + size <= rows.size; at += size) use(rows.sub(at, size));
    });
}

// The one track of a clip that has this width, for the channel of the bone.
ClipTrack only_track(const ChunkFile& ingameb, uint32_t clip_hash, uint8_t width, size_t channel) {
    const std::optional<AnimationClip> clip = load_animation_clip(ingameb, clip_hash);
    if (!clip || clip->tracks.size() != 1 || clip->tracks[0].width != width || clip->tracks[0].keys.empty())
        throw std::runtime_error(ingameb.name() + ": way of an object missing or of another kind");
    ClipTrack track = clip->tracks[0];
    track.channel = uint16_t(channel);
    return track;
}

}  // namespace

std::vector<MovingObjectRecord> read_moving_objects(const ChunkFile& trackb) {
    std::vector<MovingObjectRecord> out;
    walk_rows(trackb, kObjectsChunk, kObjectSize, [&](ByteView row) { out.push_back(read_record(row)); });
    return out;
}

Mat4 ObjectWay::place(double frame) const {
    Pose pose(pose_channel::kPerBone, 0.0f);
    std::fill_n(pose.begin() + pose_channel::kScale, 3, 1.0f);
    clip.sample(frame, pose);
    return bone_matrix(pose.data()) * origin;
}

ObjectWay load_object_way(const ChunkFile& ingameb, const MovingObjectRecord& record) {
    ObjectWay way;
    way.origin = record.origin;
    way.clip.tracks.push_back(only_track(ingameb, record.place_clip, 3, pose_channel::kTranslation));
    way.clip.tracks.push_back(only_track(ingameb, record.rotation_clip, 4, pose_channel::kRotation));
    way.clip.frames = uint32_t(way.clip.tracks[0].key_count());
    way.frames_per_second = kClipRate * double(record.speed);
    if (!(way.frames_per_second > 0)) throw std::runtime_error(ingameb.name() + ": object that runs backwards");
    return way;
}

bool ObjectTrigger::holds(const Vec3& p, bool reverse) const {
    const Vec3 way = p - centre;
    return (directions & (reverse ? 2u : 1u)) != 0 && dot(way, way) < radius * radius;
}

std::vector<ObjectTrigger> read_object_triggers(const ChunkFile& trackb, ObjectTrigger::Kind kind) {
    std::vector<ObjectTrigger> out;
    walk_rows(trackb, kTriggerSpheres, kTriggerSize, [&](ByteView row) {
        if (row.read<uint32_t>(4) != static_cast<uint32_t>(kind)) return;
        const Vec3 centre{row.read<float>(0x10), row.read<float>(0x14), row.read<float>(0x18)};
        out.push_back({row.read<uint32_t>(0xc), centre, row.read<float>(0x1c)});
    });
    return out;
}

}  // namespace nfsu
