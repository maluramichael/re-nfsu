#include "assets/scenery.h"

#include "assets/chunk_ids.h"

namespace nfsu {
namespace {

constexpr size_t kSlotSize = 0x48;
constexpr size_t kPlacementSize = 0x30;
constexpr float kMatrixScale = 1.0f / 8192.0f;  // Speed.exe 0x6cc994

SceneryModelSlot read_slot(ByteView s) {
    // +0x00..+0x14 Solid-Hashes je Detailstufe, +0x18 s16 Entfernungsstufen, +0x24 Laufzeitzeiger, +0x44 Radius.
    SceneryModelSlot slot;
    for (int i = 0; i < 6; ++i) slot.lod_hashes[i] = s.read<uint32_t>(i * 4);
    slot.radius = s.read<float>(0x44);
    return slot;
}

ScenePlacement read_placement(ByteView r) {
    // +0x00 s16 min xyz, +0x06 s16 max xyz, +0x0c s16 Slot, +0x0e Flags, +0x10 f32 Position,
    // +0x1c 3x3 s16 Drehmatrix (Zeilen, 8192 = 1.0).
    ScenePlacement p;
    p.bounds_min = {float(r.read<int16_t>(0)), float(r.read<int16_t>(2)), float(r.read<int16_t>(4))};
    p.bounds_max = {float(r.read<int16_t>(6)), float(r.read<int16_t>(8)), float(r.read<int16_t>(10))};
    p.slot = r.read<uint16_t>(0x0c);
    p.flags = r.read<uint16_t>(0x0e);
    p.world = Mat4::identity();
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            p.world.m[row][col] = float(r.read<int16_t>(0x1c + (row * 3 + col) * 2)) * kMatrixScale;
    p.world.m[3][0] = r.read<float>(0x10);
    p.world.m[3][1] = r.read<float>(0x14);
    p.world.m[3][2] = r.read<float>(0x18);
    return p;
}

}  // namespace

uint32_t SceneryModelSlot::best_hash() const {
    for (uint32_t h : lod_hashes)
        if (h) return h;
    return 0;
}

std::vector<ScenerySection> load_scenery_sections(const ChunkFile& file) {
    const ByteView bytes = file.bytes();
    std::vector<ScenerySection> out;
    file.walk([&](const Chunk& c, int) {
        if (c.id != chunk_id::ScenerySection) return;
        ScenerySection sec;
        for (const Chunk& part : file.children(c.payload)) {
            if (part.id == chunk_id::SceneryHeader) {
                sec.id = part.aligned_payload(bytes, 0x10).read<int16_t>(0x0c);
            } else if (part.id == chunk_id::SceneryModelSlots) {
                for (size_t k = 0; k + kSlotSize <= part.payload.size; k += kSlotSize)
                    sec.slots.push_back(read_slot(part.payload.sub(k, kSlotSize)));
            } else if (part.id == chunk_id::SceneryInstances) {
                const ByteView rows = part.aligned_payload(bytes, 0x10);
                for (size_t k = 0; k + kPlacementSize <= rows.size; k += kPlacementSize)
                    sec.placements.push_back(read_placement(rows.sub(k, kPlacementSize)));
            }
        }
        out.push_back(std::move(sec));
    });
    return out;
}

}  // namespace nfsu
