#pragma once
// Objects of a track that move along a clip once a car comes near: the parts of the train and the plane. Records of
// chunk 0x3b300 and spheres of chunk 0x36003 in TRACKB<id>.lzc, clips in Global/InGameB.lzc. Speed.exe 1.4: objects
// 0x578060, clip of an object 0x579750, place on the way 0x57a070, spheres 0x58e2e0. docs/module-train.md.
#include <cstdint>
#include <vector>

#include "assets/animation_clip.h"
#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// A record of chunk 0x3b300. The reader of the figures (assets/race_scenes.h) takes the same chunk.
struct MovingObjectRecord {
    uint32_t kind = 0;   // string_hash of its class
    uint32_t name = 0;   // string_hash of the object
    uint32_t shape = 0;  // of its collision, 0 without
    uint32_t model = 0;  // hash of the solid
    Mat4 origin;
    uint32_t place_clip = 0, rotation_clip = 0;
    float speed = 1;  // of the clips
};
[[nodiscard]] std::vector<MovingObjectRecord> read_moving_objects(const ChunkFile& trackb);

// The way of an object through the world.
struct ObjectWay {
    Mat4 origin;         // of the clip in the world
    AnimationClip clip;  // one bone: place and rotation per frame
    double frames_per_second = 0;

    double last_frame() const { return double(clip.frames - 1); }
    Mat4 place(double frame) const;
};
// Throws if ingameb (Global/InGameB.lzc) has no such clips.
[[nodiscard]] ObjectWay load_object_way(const ChunkFile& ingameb, const MovingObjectRecord& record);

// Sphere in chunk 0x36003: a car inside it sets an object in motion.
struct ObjectTrigger {
    enum class Kind : uint32_t { Train = 0x10006, Plane = 0x10009 };
    uint32_t directions = 0;  // of the race: bit 1 forwards, bit 2 backwards
    Vec3 centre;
    float radius = 0;  // m

    bool holds(const Vec3& p, bool reverse) const;
};
[[nodiscard]] std::vector<ObjectTrigger> read_object_triggers(const ChunkFile& trackb, ObjectTrigger::Kind kind);

}  // namespace nfsu
