#pragma once
// Static city geometry packed into shared GPU buffers: one vertex buffer per vertex stride and one
// 32-bit index buffer. Indices are rebased to absolute vertex offsets, so drawing only selects the
// stride bucket and passes the packed index offset instead of binding a VBO/VAO per model.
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
    };

    WorldPack();
    ~WorldPack();
    WorldPack(const WorldPack&) = delete;
    WorldPack& operator=(const WorldPack&) = delete;
    WorldPack(WorldPack&&) = delete;
    WorldPack& operator=(WorldPack&&) = delete;

    // Appends a model's vertices and rebased indices to the CPU-side pack. The model must stay alive.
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
    struct Entry {
        int bucket = -1;
        uint32_t index_base = 0;
    };

    Bucket buckets_[kBucketCount];
    std::vector<uint32_t> indices_;
    std::unique_ptr<render::Buffer> index_buffer_;
    std::unordered_map<const Model*, Entry> entries_;
};

}  // namespace nfsu
