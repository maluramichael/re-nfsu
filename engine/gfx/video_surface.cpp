#include "gfx/video_surface.h"

#include <cstring>
#if !NFSU_D3D9
#include "gfx/native_sprite.h"
#endif

namespace nfsu {

VideoSurface::~VideoSurface() = default;

bool VideoSurface::upload(const uint32_t* pixels, int width, int height) {
    uint8_t* target = nullptr;
    int pitch = 0;
    if (!lock(target, pitch)) return false;
    const auto row = size_t(width);
    for (int y = 0; y < height; ++y)
        std::memcpy(target + ptrdiff_t(y) * pitch, pixels + size_t(y) * row, row * sizeof(uint32_t));
    unlock();
    return true;
}

}  // namespace nfsu
