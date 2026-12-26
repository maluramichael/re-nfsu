#include "gfx/car_mesh.h"

namespace nfsu {
namespace {
constexpr uint32_t kStride = 36;
}  // namespace

bool CarMesh::supports(const Solid& s) {
    return s.vertex_stride == kStride && s.vertex_count > 0 && !s.indices.empty();
}

}  // namespace nfsu
