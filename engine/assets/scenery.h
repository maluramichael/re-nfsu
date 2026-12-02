#pragma once
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Modellslot einer Sektion (0x34102, 0x48 Byte): bis zu 6 Solid-Hashes je Detailstufe.
struct SceneryModelSlot {
    uint32_t lod_hashes[6] = {};
    float radius = 0;

    // Höchste vorhandene Detailstufe, 0 wenn keine.
    uint32_t best_hash() const;
};

// Ein platziertes Objekt (0x34103, 0x30 Byte).
struct ScenePlacement {
    uint16_t slot = 0;
    uint16_t flags = 0;
    Mat4 world;
    Vec3 bounds_min, bounds_max;
};

// Eine gestreamte Sektion der Stadt (0x80034100).
// Quelle: Caliko06 docs/re/assets.md (0x34101..0x34104), census/names_raw/assets_loadersA.tsv,
// Dekompilat Section__DrawPlacement 0x445ec0 und Placement__UnpackMatrix 0x445580.
struct ScenerySection {
    int16_t id = 0;
    std::vector<SceneryModelSlot> slots;
    std::vector<ScenePlacement> placements;
};

std::vector<ScenerySection> load_scenery_sections(const ChunkFile& file);

}  // namespace nfsu
