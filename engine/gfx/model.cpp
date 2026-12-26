#include "gfx/model.h"

#include "assets/texture_material.h"

namespace nfsu {

void MaterialTable::add_all(const std::vector<TextureMaterial>& materials) {
    for (const TextureMaterial& m : materials) by_hash_[m.hash] = m;
}

const TextureMaterial* MaterialTable::find(uint32_t texture_hash) const {
    auto it = by_hash_.find(texture_hash);
    return it != by_hash_.end() ? &it->second : nullptr;
}

bool Model::supports(const Solid& s) {
    return (s.vertex_stride == solid_stride::Car || s.vertex_stride == solid_stride::World ||
            s.vertex_stride == solid_stride::Skinned) &&
           s.vertex_count > 0 && !s.indices.empty();
}

uint32_t Model::group_texture(const MeshGroup& g) const {
    return g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
}

}  // namespace nfsu
