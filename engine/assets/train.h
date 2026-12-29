#pragma once
// The freight train of a drag track: its parts, the way they drive and the places that start it. Speed.exe 1.4:
// objects 0x57b660 and 0x57bdd0, start 0x4281e0. docs/module-train.md.
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "assets/collision_shape.h"
#include "assets/moving_object.h"

namespace nfsu {

struct TrainPart {
    uint32_t model = 0;  // hash of the solid
    CollisionShape shape;
    double first_frame = 0;  // of the way, where it stands until the train starts
};

struct TrainData {
    std::vector<TrainPart> parts;  // the engine first, then the cars from the last one of the train on
    ObjectWay way;                 // of every part
    std::vector<ObjectTrigger> triggers;
};

// Whether the train stands on this track. Eight have it, only on 1201 a player gets to the place that starts it.
[[nodiscard]] bool has_train(const ChunkFile& trackb);
// The train of a track that has one, throws otherwise. ingameb: Global/InGameB.lzc with the way.
[[nodiscard]] TrainData load_train(const ChunkFile& trackb, const ChunkFile& ingameb);

}  // namespace nfsu
