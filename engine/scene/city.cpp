#include "scene/city.h"

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "core/log.h"
#include "gfx/texture_cache.h"

namespace nfsu {

City::City(IDirect3DDevice9* device, TextureCache& textures, const std::string& stream_path) {
    const ChunkFile file = ChunkFile::load(stream_path);
    textures.add_all(load_texture_packs(file));

    size_t skipped = 0;
    for (const Solid& s : load_solids(file)) {
        if (models_.count(s.hash)) continue;
        if (!Model::supports(s)) {
            ++skipped;
            continue;
        }
        models_.emplace(s.hash, std::make_unique<Model>(device, s));
    }

    size_t unresolved = 0;
    const std::vector<ScenerySection> sections = load_scenery_sections(file);
    section_count_ = sections.size();
    for (const ScenerySection& sec : sections) {
        for (const ScenePlacement& p : sec.placements) {
            if (p.slot >= sec.slots.size()) {
                ++unresolved;
                continue;
            }
            auto it = models_.find(sec.slots[p.slot].best_hash());
            if (it == models_.end()) {
                ++unresolved;
                continue;
            }
            items_.push_back({it->second.get(), p.world, {p.world.m[3][0], p.world.m[3][1], p.world.m[3][2]}});
        }
    }
    log_line("Stadt %s: %u Sektionen, %u Modelle (%u Formate offen), %u Platzierungen (%u ohne Modell)",
             stream_path.c_str(), unsigned(section_count_), unsigned(models_.size()), unsigned(skipped),
             unsigned(items_.size()), unsigned(unresolved));
}

void City::draw(IDirect3DDevice9* device, const TextureCache& textures, Vec3 eye, float max_distance) const {
    const float max_sq = max_distance * max_distance;
    for (const Item& item : items_) {
        const Vec3 d = item.center - eye;
        if (dot(d, d) > max_sq) continue;
        item.model->draw(device, textures, item.world);
    }
}

float City::height_near(Vec3 p) const {
    float best = 1e30f, z = 0;
    for (const Item& item : items_) {
        const float dx = item.center.x - p.x, dy = item.center.y - p.y;
        const float d = dx * dx + dy * dy;
        if (d < best) {
            best = d;
            z = item.center.z;
        }
    }
    return z;
}

}  // namespace nfsu
