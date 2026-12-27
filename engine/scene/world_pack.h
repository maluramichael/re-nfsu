#pragma once
// Static city geometry packed into shared GPU buffers: one vertex buffer per vertex stride and one index buffer.
// Drawing selects the stride bucket and passes the place of the model in both, instead of binding buffers per model.
// The indices keep their 16 bits and count from the first vertex of the model (Direct3D 9 cards need no 32 bit
// indices).
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

#include "assets/solid.h"
#include "gfx/model.h"

namespace nfsu {

class WorldPack {
public:
    static constexpr int kBucketCount = 3;  // 24, 36 and 60 byte vertex formats

    struct ModelRange {
        int bucket = -1;
        uint32_t index_base = 0;
        uint32_t base_vertex = 0;
        uint32_t vertex_count = 0;
    };

    WorldPack();
    ~WorldPack();
    WorldPack(const WorldPack&) = delete;
    WorldPack& operator=(const WorldPack&) = delete;
    WorldPack(WorldPack&&) = delete;
    WorldPack& operator=(WorldPack&&) = delete;

    // Appends a model's vertices and indices to the CPU-side pack. The model must stay alive.
    void add(const Model* model, const Solid& solid);
    // Uploads the accumulated geometry once after all city blocks have been loaded.
    void build(GfxDevice* device);

    // Throws std::logic_error if the model was not added to the pack.
    ModelRange locate(const Model* model) const;
    // Binds the shared vertex and index buffers for one stride bucket.
    void bind(GfxDevice* device, int bucket) const;

private:
    struct Bucket {
        uint32_t stride = 0;
        uint32_t vertex_count = 0;
        std::vector<uint8_t> vertices;
        std::unique_ptr<render::Buffer> buffer;
    };
    Bucket buckets_[kBucketCount];
    std::vector<uint16_t> indices_;
    std::unique_ptr<render::Buffer> index_buffer_;
    std::unordered_map<const Model*, ModelRange> entries_;
};

}  // namespace nfsu
