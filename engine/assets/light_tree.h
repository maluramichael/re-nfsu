#pragma once
// The light tree of a track: the street lamps as they light the cars. Chunk 0x80135000 in TRACKB<id>.lzc, loaded by
// LightPack_Load 0x540f10 and asked by LightTree_Query 0x5413e0 (walk 0x58dc50 and 0x58dca0, one light 0x5411b0),
// all Speed.exe 1.4, read in Caliko06 census/ghidra/decomp_0x4a6800_0x54c000.c and decomp_0x54c000_0x5f1800.c.
// The flares that are seen at the lamps are another list (assets/scenery_flares.h).
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

struct TrackLight {
    Vec3 position;
    float color[3] = {};  // r, g, b, 0..255
    float radius = 0;     // no light from here on, m
    float inner = 0;      // full light up to here, m
};

// The lamps that reach a point, each with its share of 0..1.
struct LightHits {
    static constexpr size_t kMax = 10;  // 0x5413e0 stops at ten lights
    struct Hit {
        const TrackLight* light = nullptr;
        float weight = 0;
    };
    std::array<Hit, kMax> hits{};
    size_t count = 0;
};

class LightTree {
public:
    // An empty tree when the file has none. Throws std::runtime_error on broken data.
    static LightTree load(const ChunkFile& trackb);

    [[nodiscard]] LightHits query(Vec3 point) const;

    const std::vector<TrackLight>& lights() const { return lights_; }

private:
    // A box. children > 0: items are the boxes inside it. Else it is a leaf with -children lights.
    struct Node {
        Vec3 center, half;
        int children = 0;
        std::array<uint16_t, LightHits::kMax> items{};
    };
    [[nodiscard]] const Node* find_leaf(const Node& node, Vec3 point) const;

    std::vector<Node> nodes_;  // the root first
    std::vector<TrackLight> lights_;
};

}  // namespace nfsu
