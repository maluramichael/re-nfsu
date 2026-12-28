#include "assets/collision_shape.h"

#include <stdexcept>
#include <utility>

namespace nfsu {
namespace {

constexpr uint32_t kContainer = 0x80034020, kHeader = 0x00039200, kVertices = 0x00039201, kNeighbours = 0x00039202;
constexpr size_t kStride = 0x30, kKey = 0x18, kName = 0x1c;

void read_mesh(ByteView vertices, ByteView list, const std::string& file, CollisionShape& shape) {
    for (size_t o = 0; o + kStride <= vertices.size; o += kStride) {
        const size_t count = vertices.read<uint16_t>(o + 0x8), first = vertices.read<uint16_t>(o + 0xa);
        if (count > vertices.size / kStride) throw std::runtime_error(file + ": neighbours of a collision shape");
        std::vector<uint16_t> adjacent(count);
        for (size_t k = 0; k < count; ++k) adjacent[k] = list.read<uint16_t>((first + k) * 2);
        shape.neighbours.push_back(std::move(adjacent));
        shape.points.push_back(
            {vertices.read<float>(o + 0x10), vertices.read<float>(o + 0x14), vertices.read<float>(o + 0x18)});
    }
}

}  // namespace

std::vector<CollisionShape> load_collision_shapes(const ChunkFile& file) {
    std::vector<CollisionShape> shapes;
    const ByteView bytes = file.bytes();
    file.walk([&](const Chunk& c, int) {
        if (c.id != kContainer) return;
        const std::vector<Chunk> parts = file.children(c.payload);
        for (size_t i = 0; i + 2 < parts.size(); ++i) {
            if (parts[i].id != kHeader || parts[i + 1].id != kVertices || parts[i + 2].id != kNeighbours) continue;
            const ByteView header = parts[i].aligned_payload(bytes, 16);
            if (header.size <= kName) continue;
            CollisionShape shape;
            shape.key = header.read<uint32_t>(kKey);
            shape.name = header.read_string(kName, header.size - kName);
            read_mesh(parts[i + 1].aligned_payload(bytes, 16), parts[i + 2].aligned_payload(bytes, 16), file.name(),
                      shape);
            shapes.push_back(std::move(shape));
        }
    });
    return shapes;
}

}  // namespace nfsu
