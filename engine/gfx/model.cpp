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
    return (s.vertex_stride == solid_stride::kCar || s.vertex_stride == solid_stride::kWorld ||
            s.vertex_stride == solid_stride::kSkinned) &&
           s.vertex_count > 0 && !s.indices.empty();
}

// Benachbarte Gruppen mit derselben Textur und lückenlos folgendem Indexbereich werden zu einem Zeichenaufruf
// zusammengefasst. Innerhalb des Modells ist die Reihenfolge gleich, das Ergebnis also unverändert.
void Model::merge_groups(const Solid& solid) {
    groups_.reserve(solid.groups.size());
    for (const MeshGroup& g : solid.groups) {
        if (g.index_count == 0) continue;
        if (!groups_.empty()) {
            MeshGroup& prev = groups_.back();
            if (prev.start_index + prev.index_count == g.start_index && group_texture(prev) == group_texture(g) &&
                prev.material_slot == g.material_slot && prev.flags == g.flags && prev.bones == g.bones) {
                prev.index_count += g.index_count;
                continue;
            }
        }
        groups_.push_back(g);
    }
}

uint32_t Model::group_texture(const MeshGroup& g) const {
    return g.texture_slot < texture_hashes_.size() ? texture_hashes_[g.texture_slot] : 0;
}

uint32_t Model::group_material(const MeshGroup& g) const {
    return g.material_slot < material_hashes_.size() ? material_hashes_[g.material_slot] : 0;
}

}  // namespace nfsu
