#pragma once
#include <cstdint>
#include <vector>

#include "assets/chunk.h"

namespace nfsu {

// Detailstufen-Schwellen eines Modellslots (0x34102 +0x18, 6 x s16), die assets/scenery.h nicht liest.
// Bedeutung aus Section__DrawPlacement 0x445ec0: Schwelle i ist die kleinste projizierte Größe
// (Bildpunkte, siehe scene/world_view.h), ab der Stufe i gezeichnet wird. Stufen 0..3 für normale
// Ansichten, 4 für Ansichten mit Flag 0x800, 5 für Flag 0x1000.
struct SlotLod {
    int16_t min_size[6] = {};
};

// Je Sektion 0x80034100 (Reihenfolge wie load_scenery_sections) die Schwellen aller Slots.
std::vector<std::vector<SlotLod>> load_scenery_lods(const ChunkFile& file);

}  // namespace nfsu
