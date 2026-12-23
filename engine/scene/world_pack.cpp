#include "scene/world_pack.h"

#ifndef _WIN32
#include <cstddef>
#include <stdexcept>
#include <string>

namespace nfsu {
namespace {

int bucket_for_stride(uint32_t stride) {
    switch (stride) {
        case solid_stride::World:
            return 0;
        case solid_stride::Car:
            return 1;
        case solid_stride::Skinned:
            return 2;
        default:
            return -1;
    }
}

}  // namespace

WorldPack::WorldPack() = default;
WorldPack::~WorldPack() = default;

void WorldPack::add(const Model* model, const Solid& solid) {
    const int b = bucket_for_stride(solid.vertex_stride);
    if (b < 0) throw std::logic_error("WorldPack: unbekannter Vertexstride " + std::to_string(solid.vertex_stride));
    if (entries_.count(model) != 0) throw std::logic_error("WorldPack: Modell doppelt");
    if (solid.vertices.size() != size_t(solid.vertex_count) * solid.vertex_stride)
        throw std::runtime_error("WorldPack: Vertexdaten passen nicht zum Stride");
    if (solid.vertices.size() > UINT32_MAX) throw std::runtime_error("WorldPack: zu viele Vertexdaten");
    Bucket& bucket = buckets_[b];
    if (bucket.stride == 0) bucket.stride = solid.vertex_stride;
    const uint32_t base_vertex = bucket.vertex_count;
    if (solid.vertex_count > UINT32_MAX - base_vertex) throw std::overflow_error("WorldPack: Vertexindex läuft über");
    bucket.vertices.insert(bucket.vertices.end(), solid.vertices.begin(), solid.vertices.end());
    bucket.vertex_count += solid.vertex_count;

    Entry entry;
    entry.bucket = b;
    entry.index_base = uint32_t(indices_.size());
    if (solid.indices.size() > UINT32_MAX - indices_.size())
        throw std::overflow_error("WorldPack: Indexliste läuft über");
    for (uint16_t index : solid.indices) {
        if (index >= solid.vertex_count) throw std::runtime_error("WorldPack: Index außerhalb des Modells");
        indices_.push_back(base_vertex + index);
    }
    entries_.emplace(model, entry);
}

void WorldPack::build(GfxDevice* device) {
    for (Bucket& bucket : buckets_) {
        if (bucket.vertices.empty()) continue;
        render::BufferDesc desc;
        desc.size = uint32_t(bucket.vertices.size());
        desc.kind = render::BufferKind::Vertex;
        desc.usage = render::BufferUsage::Static;
        bucket.buffer = device->create_buffer(desc);
        if (!bucket.buffer) throw std::runtime_error("Stadt: gepackter Vertexpuffer nicht anlegbar");
        bucket.buffer->update(0, bucket.vertices.data(), desc.size);
        bucket.vertices.clear();
        bucket.vertices.shrink_to_fit();
    }
    if (!indices_.empty()) {
        if (indices_.size() > UINT32_MAX / sizeof(uint32_t))
            throw std::overflow_error("WorldPack: Indexpuffer zu groß");
        render::BufferDesc desc;
        desc.size = uint32_t(indices_.size() * sizeof(uint32_t));
        desc.kind = render::BufferKind::Index;
        desc.usage = render::BufferUsage::Static;
        desc.index32 = true;
        index_buffer_ = device->create_buffer(desc);
        if (!index_buffer_) throw std::runtime_error("Stadt: gepackter Indexpuffer nicht anlegbar");
        index_buffer_->update(0, indices_.data(), desc.size);
        indices_.clear();
        indices_.shrink_to_fit();
    }
}

WorldPack::ModelRange WorldPack::locate(const Model* model) const {
    auto it = entries_.find(model);
    if (it == entries_.end()) throw std::logic_error("WorldPack: Modell nicht gepackt");
    return {it->second.bucket, it->second.index_base};
}

void WorldPack::bind(GfxDevice* device, int b) const {
    if (b < 0 || b >= kBucketCount || !buckets_[b].buffer || !index_buffer_)
        throw std::logic_error("WorldPack: ungültiger Bucket");
    const Bucket& bucket = buckets_[b];
    device->set_vertex_buffer(0, bucket.buffer.get(), 0, bucket.stride);
    device->set_index_buffer(index_buffer_.get());
}

}  // namespace nfsu
#endif
