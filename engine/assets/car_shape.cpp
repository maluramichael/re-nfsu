#include "assets/car_shape.h"

#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kContainer = 0x80034020, kHeader = 0x00039200, kVertices = 0x00039201, kNeighbours = 0x00039202;
constexpr size_t kStride = 0x30;

}  // namespace

CarShape load_car_shape(const ChunkFile& geometry, const std::string& car) {
    CarShape shape;
    const ByteView file = geometry.bytes();
    const std::string wanted = car + "_CV";
    geometry.walk([&](const Chunk& c, int) {
        if (c.id != kContainer || !shape.points.empty()) return;
        const std::vector<Chunk> parts = geometry.children(c.payload);
        for (size_t i = 0; i + 2 < parts.size() && shape.points.empty(); ++i) {
            if (parts[i].id != kHeader || parts[i + 1].id != kVertices || parts[i + 2].id != kNeighbours) continue;
            const ByteView h = parts[i].aligned_payload(file, 16);
            if (h.size <= 0x1c || h.read_string(0x1c, h.size - 0x1c) != wanted) continue;
            const ByteView v = parts[i + 1].aligned_payload(file, 16);
            const ByteView list = parts[i + 2].aligned_payload(file, 16);
            for (size_t o = 0; o + kStride <= v.size; o += kStride) {
                const size_t count = v.read<uint16_t>(o + 0x8), first = v.read<uint16_t>(o + 0xa);
                if (count > v.size / kStride) throw std::runtime_error(geometry.name() + ": car shape neighbours");
                std::vector<uint16_t> adjacent(count);
                for (size_t k = 0; k < count; ++k) adjacent[k] = list.read<uint16_t>((first + k) * 2);
                shape.neighbours.push_back(std::move(adjacent));
                shape.points.push_back({v.read<float>(o + 0x10), v.read<float>(o + 0x14), v.read<float>(o + 0x18)});
            }
        }
    });
    return shape;
}

}  // namespace nfsu
