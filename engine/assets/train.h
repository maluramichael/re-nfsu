#pragma once
// The freight train of a drag track: its parts, the way they drive and the places that start it. Speed.exe 1.4:
// objects 0x57b660 and 0x57bdd0, place on the way 0x57a070, start 0x4281e0. docs/module-train.md.
#include <cstdint>
#include <vector>

#include "assets/animation_clip.h"
#include "assets/chunk.h"
#include "assets/collision_shape.h"
#include "core/math.h"

namespace nfsu {

struct TrainPart {
    uint32_t model = 0;  // hash of the solid
    CollisionShape shape;
    double first_frame = 0;  // of the way, where it stands until the train starts
};

// Sphere of kind 0x10006 in chunk 0x36003: a player inside it may start the train.
struct TrainTrigger {
    uint32_t directions = 0;  // bit 1 forwards, bit 2 backwards
    Vec3 centre;
    float radius = 0;  // m
};

struct TrainData {
    std::vector<TrainPart> parts;  // the engine first, then the cars from the last one of the train on
    Mat4 origin;                   // of the way in the world
    AnimationClip way;             // one bone: place and rotation of a part per frame
    double frames_per_second = 0;
    std::vector<TrainTrigger> triggers;

    // Matrix of a part that is in this frame of the way.
    Mat4 place(double frame) const;
};

// Whether the train stands on this track. Eight have it, only on 1201 a player gets to the place that starts it.
[[nodiscard]] bool has_train(const ChunkFile& trackb);
// The train of a track that has one, throws otherwise. ingameb: Global/InGameB.lzc with the way.
[[nodiscard]] TrainData load_train(const ChunkFile& trackb, const ChunkFile& ingameb);

}  // namespace nfsu
