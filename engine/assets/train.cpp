#include "assets/train.h"

#include <algorithm>
#include <stdexcept>

#include "core/hash.h"

namespace nfsu {
namespace {

constexpr uint32_t kEngine = string_hash("TrainEngine"), kCar = string_hash("TrainCar");
constexpr double kFramesBetween = 6;  // from one part to the next (0x6b5c10)

// The engine first.
std::vector<MovingObjectRecord> read_parts(const ChunkFile& trackb) {
    std::vector<MovingObjectRecord> out = read_moving_objects(trackb);
    const auto other = [](const MovingObjectRecord& r) { return r.kind != kEngine && r.kind != kCar; };
    out.erase(std::remove_if(out.begin(), out.end(), other), out.end());
    std::stable_partition(out.begin(), out.end(), [](const MovingObjectRecord& r) { return r.kind == kEngine; });
    return out;
}

CollisionShape find_shape(const std::vector<CollisionShape>& shapes, uint32_t key, const std::string& file) {
    const auto found = std::find_if(shapes.begin(), shapes.end(), [&](const auto& s) { return s.key == key; });
    if (found == shapes.end() || found->points.empty())
        throw std::runtime_error(file + ": train without its collision shape");
    return *found;
}

}  // namespace

bool has_train(const ChunkFile& trackb) {
    const std::vector<MovingObjectRecord> records = read_parts(trackb);
    return !records.empty() && records.front().kind == kEngine;
}

TrainData load_train(const ChunkFile& trackb, const ChunkFile& ingameb) {
    const std::vector<MovingObjectRecord> records = read_parts(trackb);
    if (records.empty() || records.front().kind != kEngine) throw std::runtime_error(trackb.name() + ": no train");
    TrainData train;
    train.triggers = read_object_triggers(trackb, ObjectTrigger::Kind::Train);
    train.way = load_object_way(ingameb, records.front());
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
