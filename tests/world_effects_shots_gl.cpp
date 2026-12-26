#include "world_effects_shots.h"

#include <cstring>
#include <vector>

#include "core/file.h"
#include "gfx/device.h"
#include "render/device.h"

namespace nfsu::test {

// Schreibt eine Zieltextur (A8R8G8B8) als 24-Bit-BMP.
bool save_texture(Device& device, GfxTexture* tex, const std::string& path) {
    if (!tex) return false;
    (void)device;
    const render::TextureData data = tex->lock(0, render::LockMode::Read);
    if (!data.bits) return false;
    const uint32_t w = tex->width(), h = tex->height(), row = (w * 3 + 3) & ~3u;
    const bool bgra = tex->format() == render::Format::BGRA8 || tex->format() == render::Format::BGRX8;
    std::vector<uint8_t> bmp(54 + size_t(row) * h);
    auto put32 = [&](size_t at, uint32_t v) { std::memcpy(&bmp[at], &v, 4); };
    bmp[0] = 'B';
    bmp[1] = 'M';
    put32(2, uint32_t(bmp.size()));
    put32(10, 54);
    put32(14, 40);
    put32(18, w);
    put32(22, h);
    bmp[26] = 1;
    bmp[28] = 24;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* s = static_cast<const uint8_t*>(data.bits) + size_t(y) * data.pitch;
        uint8_t* d = &bmp[54 + size_t(h - 1 - y) * row];
        for (uint32_t x = 0; x < w; ++x) {
            d[x * 3 + 0] = bgra ? s[x * 4 + 0] : s[x * 4 + 2];
            d[x * 3 + 1] = s[x * 4 + 1];
            d[x * 3 + 2] = bgra ? s[x * 4 + 2] : s[x * 4 + 0];
        }
    }
    tex->unlock(0);
    return write_file(path, bmp.data(), bmp.size());
}

}  // namespace nfsu::test
