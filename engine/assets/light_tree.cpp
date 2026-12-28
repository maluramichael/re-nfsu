#include "assets/light_tree.h"

#include <cmath>
#include <cstdlib>
#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kPack = 0x80135000, kHeader = 0x135001, kNodes = 0x135002, kLights = 0x135003;
constexpr size_t kHeaderSize = 0x1c, kNodeHeader = 0x10, kNodeSize = 0x30, kLightSize = 0x60;
constexpr uint32_t kVersion = 3;

// Light type at +4. The game data has only this one and four "AmbientSun" of type 0, which 0x5411b0 keeps apart and
// the car lighting does not read. The spot lights the code knows (type 3) are in no track.
constexpr uint8_t kLampType = 2;

bool inside(Vec3 center, Vec3 half, Vec3 p) {  // 0x58dc50: strictly inside
    return std::fabs(p.x - center.x) < half.x && std::fabs(p.y - center.y) < half.y &&
           std::fabs(p.z - center.z) < half.z;
}

Vec3 read_vec3(const ByteView& r, size_t offset) {
    return {r.read<float>(offset), r.read<float>(offset + 4), r.read<float>(offset + 8)};
}

TrackLight read_light(const ByteView& r) {
    TrackLight l;
    const bool lamp = r.read<uint8_t>(4) == kLampType && r.read<uint8_t>(7) == 1;  // +7: switched on
    for (size_t ch = 0; ch < 3; ++ch) l.color[ch] = r.read<uint8_t>(0xc + ch);
    l.position = read_vec3(r, 0x10);
    l.radius = lamp ? r.read<float>(0x1c) : 0.0f;  // radius 0 reaches nothing
    l.inner = r.read<float>(0x30);
    return l;
}

}  // namespace

LightTree LightTree::load(const ChunkFile& trackb) {
    const ByteView bytes = trackb.bytes();
    ByteView header, nodes, lights;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kPack) return;
        for (const Chunk& part : trackb.children(c.payload)) {
            if (part.id == kHeader) header = part.aligned_payload(bytes, 0x10);
            if (part.id == kNodes) nodes = part.aligned_payload(bytes, 0x10);
            if (part.id == kLights) lights = part.aligned_payload(bytes, 0x10);
        }
    });
    LightTree tree;
    if (header.size < kHeaderSize || header.read<uint32_t>(8) != kVersion) return tree;
    const auto broken = [&](const char* what) { return std::runtime_error(trackb.name() + ": light tree " + what); };
    const size_t light_count = header.read<uint32_t>(0x18);
    if (light_count == 0) return tree;
    if (light_count > lights.size / kLightSize) throw broken("has fewer lights than its header says");
    if (nodes.size < kNodeHeader) throw broken("has no boxes");
    const size_t node_count = nodes.read<uint16_t>(8);
    if (node_count > (nodes.size - kNodeHeader) / kNodeSize) throw broken("has fewer boxes than its header says");

    for (size_t i = 0; i < light_count; ++i) tree.lights_.push_back(read_light(lights.sub(i * kLightSize, kLightSize)));
    for (size_t i = 0; i < node_count; ++i) {
        const ByteView r = nodes.sub(kNodeHeader + i * kNodeSize, kNodeSize);
        Node n;
        n.center = read_vec3(r, 0);
        n.children = r.read<int16_t>(0xe);
        n.half = read_vec3(r, 0x10);
        const size_t used = static_cast<size_t>(std::abs(n.children));
        if (used > n.items.size()) throw broken("has a box with more than ten entries");
        for (size_t k = 0; k < used; ++k) {
            n.items[k] = r.read<uint16_t>(0x1c + 2 * k);
            // A child comes after its parent: that way the walk ends.
            if (n.children > 0 && (n.items[k] <= i || n.items[k] >= node_count)) throw broken("points to a wrong box");
            if (n.children < 0 && n.items[k] >= light_count) throw broken("points to a wrong light");
        }
        tree.nodes_.push_back(n);
    }
    return tree;
}

const LightTree::Node* LightTree::find_leaf(const Node& node, Vec3 p) const {
    for (int i = 0; i < node.children; ++i) {
        const Node& child = nodes_[node.items[static_cast<size_t>(i)]];
        if (!inside(child.center, child.half, p)) continue;
        if (child.children <= 0) return &child;
        if (const Node* leaf = find_leaf(child, p)) return leaf;
    }
    return nullptr;
}

LightHits LightTree::query(Vec3 p) const {
    LightHits out;
    if (nodes_.empty() || !inside(nodes_[0].center, nodes_[0].half, p)) return out;
    const Node* leaf = nodes_[0].children > 0 ? find_leaf(nodes_[0], p) : &nodes_[0];
    if (!leaf) return out;
    for (int i = 0; i < -leaf->children; ++i) {
        const TrackLight& l = lights_[leaf->items[static_cast<size_t>(i)]];
        const Vec3 d = l.position - p;
        const float d2 = d.x * d.x + d.y * d.y + d.z * d.z;
        const float r2 = l.radius * l.radius, in2 = l.inner * l.inner;
        if (d2 >= r2) continue;
        // 0x5411b0: full up to the inner radius, then linear in the squared distance down to nothing.
        const float weight = d2 > in2 ? 1.0f - (d2 - in2) / (r2 - in2) : 1.0f;
        out.hits[out.count++] = {&l, weight};
    }
    return out;
}

}  // namespace nfsu
