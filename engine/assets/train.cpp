#include "assets/train.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include "assets/skeleton.h"
#include "assets/sound_spheres.h"
#include "core/hash.h"

namespace nfsu {
namespace {

constexpr uint32_t kObjectsChunk = 0x3b300;
constexpr size_t kObjectSize = 0xa0, kTriggerSize = 0x20;
constexpr uint32_t kTrainTrigger = 0x10006;
constexpr double kClipRate = 30;      // frames per second at the speed 1 (0x47b290)
constexpr double kFramesBetween = 6;  // from one part to the next (0x6b5c10)

// A record of chunk 0x3b300. The reader of the figures (assets/race_scenes.h) takes the same chunk.
struct TrainRecord {
    bool engine = false;
    Mat4 origin;
    uint32_t shape = 0, model = 0;
    uint32_t place_clip = 0, rotation_clip = 0;
    float speed = 0;
};

std::optional<TrainRecord> read_record(ByteView r) {
    const auto kind = r.read<uint32_t>(0);
    TrainRecord out;
    out.engine = kind == string_hash("TrainEngine");
    if (!out.engine && kind != string_hash("TrainCar")) return std::nullopt;
    out.shape = r.read<uint32_t>(8);
    for (size_t i = 0; i < 16; ++i) out.origin.m[i / 4][i % 4] = r.read<float>(0x10 + i * 4);
    out.model = r.read<uint32_t>(0x50);
    out.place_clip = r.read<uint32_t>(0x80);
    out.rotation_clip = r.read<uint32_t>(0x84);
    out.speed = r.read<float>(0x94);
    return out;
}

std::vector<TrainRecord> read_records(const ChunkFile& trackb) {
    std::vector<TrainRecord> out;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kObjectsChunk) return;
        const ByteView rows = c.aligned_payload(trackb.bytes(), 0x10);
        for (size_t at = 0; at + kObjectSize <= rows.size; at += kObjectSize)
            if (const auto record = read_record(rows.sub(at, kObjectSize))) out.push_back(*record);
    });
    std::stable_partition(out.begin(), out.end(), [](const TrainRecord& r) { return r.engine; });
    return out;
}

std::vector<TrainTrigger> read_triggers(const ChunkFile& trackb) {
    std::vector<TrainTrigger> out;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kTriggerSpheres) return;
        const ByteView rows = c.aligned_payload(trackb.bytes(), 0x10);
        for (size_t at = 0; at + kTriggerSize <= rows.size; at += kTriggerSize) {
            if (rows.read<uint32_t>(at + 4) != kTrainTrigger) continue;
            const Vec3 centre{rows.read<float>(at + 0x10), rows.read<float>(at + 0x14), rows.read<float>(at + 0x18)};
            out.push_back({rows.read<uint32_t>(at + 0xc), centre, rows.read<float>(at + 0x1c)});
        }
    });
    return out;
}

// The one track of a clip that has this width, for the channel of the bone.
ClipTrack only_track(const ChunkFile& ingameb, uint32_t clip_hash, uint8_t width, size_t channel) {
    const std::optional<AnimationClip> clip = load_animation_clip(ingameb, clip_hash);
    if (!clip || clip->tracks.size() != 1 || clip->tracks[0].width != width || clip->tracks[0].keys.empty())
        throw std::runtime_error(ingameb.name() + ": way of the train missing or of another kind");
    ClipTrack track = clip->tracks[0];
    track.channel = uint16_t(channel);
    return track;
}

AnimationClip read_way(const ChunkFile& ingameb, const TrainRecord& record) {
    AnimationClip way;
    way.tracks.push_back(only_track(ingameb, record.place_clip, 3, pose_channel::kTranslation));
    way.tracks.push_back(only_track(ingameb, record.rotation_clip, 4, pose_channel::kRotation));
    way.frames = uint32_t(way.tracks[0].key_count());
    return way;
}

CollisionShape find_shape(const std::vector<CollisionShape>& shapes, uint32_t key, const std::string& file) {
    const auto found = std::find_if(shapes.begin(), shapes.end(), [&](const auto& s) { return s.key == key; });
    if (found == shapes.end() || found->points.empty())
        throw std::runtime_error(file + ": train without its collision shape");
    return *found;
}

}  // namespace

Mat4 TrainData::place(double frame) const {
    Pose pose(pose_channel::kPerBone, 0.0f);
    std::fill_n(pose.begin() + pose_channel::kScale, 3, 1.0f);
    way.sample(frame, pose);
    return bone_matrix(pose.data()) * origin;
}

bool has_train(const ChunkFile& trackb) {
    const std::vector<TrainRecord> records = read_records(trackb);
    return !records.empty() && records.front().engine;
}

TrainData load_train(const ChunkFile& trackb, const ChunkFile& ingameb) {
    const std::vector<TrainRecord> records = read_records(trackb);
    if (records.empty() || !records.front().engine) throw std::runtime_error(trackb.name() + ": no train");
    TrainData train;
    train.triggers = read_triggers(trackb);
    const TrainRecord& engine = records.front();
    train.origin = engine.origin;
    train.way = read_way(ingameb, engine);
    train.frames_per_second = kClipRate * double(engine.speed);
    if (!(train.frames_per_second > 0)) throw std::runtime_error(trackb.name() + ": train without speed");
    const std::vector<CollisionShape> shapes = load_collision_shapes(trackb);
    const size_t cars = records.size() - 1;
    for (size_t i = 0; i < records.size(); ++i) {
        const size_t behind = i == 0 ? cars : i - 1;  // the engine leads
        train.parts.push_back(
            {records[i].model, find_shape(shapes, records[i].shape, trackb.name()), kFramesBetween * double(behind)});
    }
    return train;
}

}  // namespace nfsu
