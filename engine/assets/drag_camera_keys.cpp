#include "assets/drag_camera_keys.h"

#include <stdexcept>

#include "assets/chunk_ids.h"

namespace nfsu {
namespace {

constexpr uint32_t kMagic = 0x12345678;
constexpr uint32_t kVersion = 4;  // the original also reads 0..3 with shorter keys (0x47fcc0), no file has them
constexpr size_t kHeader = 8;
constexpr size_t kKeySize = 0x4c;

DragCameraKey read_key(ByteView r) {
    DragCameraKey k;
    k.type = r.read<uint8_t>(0);
    k.take_over = r.read<uint8_t>(1) != 0;
    k.eye_curve = r.read<uint8_t>(2) != 0;
    k.target_curve = r.read<uint8_t>(3) != 0;
    k.eye_on_car = r.read<uint8_t>(4) != 0;
    k.target_on_car = r.read<uint8_t>(5) != 0;
    k.distance = r.read<float>(8);
    for (size_t i = 0; i < 2; ++i) {
        k.eye[i] = r.read<Vec3>(0xc + i * sizeof(Vec3));
        k.target[i] = r.read<Vec3>(0x24 + i * sizeof(Vec3));
        k.focal[i] = r.read<float>(0x3c + i * sizeof(float));
        k.near_plane[i] = r.read<float>(0x44 + i * sizeof(float));
    }
    return k;
}

}  // namespace

std::vector<DragCameraKey> load_drag_camera_keys(const ChunkFile& trackb) {
    std::vector<DragCameraKey> out;
    for (const Chunk& c : trackb.top_level()) {
        const ByteView p = c.payload;
        if (c.id != chunk_id::DragCameras || p.empty()) continue;
        if (p.read<uint32_t>(0) != kMagic || p.read<uint32_t>(4) != kVersion || (p.size - kHeader) % kKeySize != 0)
            throw std::runtime_error(trackb.name() + ": drag cameras 0x3b200 in an unknown layout");
        for (size_t o = kHeader; o < p.size; o += kKeySize) out.push_back(read_key(p.sub(o, kKeySize)));
    }
    return out;
}

}  // namespace nfsu
