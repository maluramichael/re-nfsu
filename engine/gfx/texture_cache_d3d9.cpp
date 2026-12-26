#include "gfx/texture_cache.h"

#include <cstring>

namespace nfsu {
namespace {

D3DFORMAT to_d3d(PixelFormat f) {
    switch (f) {
        case PixelFormat::DXT1:
            return D3DFMT_DXT1;
        case PixelFormat::DXT3:
            return D3DFMT_DXT3;
        case PixelFormat::DXT5:
            return D3DFMT_DXT5;
        case PixelFormat::X8R8G8B8:
            return D3DFMT_X8R8G8B8;
        default:
            return D3DFMT_A8R8G8B8;
    }
}

}  // namespace

TextureCache::Handle TextureCache::create(const TextureImage& img) const {
    ComPtr<IDirect3DTexture9> tex;
    if (FAILED(device_->CreateTexture(img.width, img.height, img.mip_count, 0, to_d3d(img.format), D3DPOOL_MANAGED,
                                      tex.put(), nullptr)))
        return {};

    const bool done =
        for_each_mip(img, img.mip_count, [&](uint32_t level, const uint8_t* pixels, size_t row_bytes, uint32_t rows) {
            D3DLOCKED_RECT lr;
            if (FAILED(tex->LockRect(level, &lr, nullptr, 0))) return false;
            for (uint32_t y = 0; y < rows; ++y)
                std::memcpy(static_cast<uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch, pixels + y * row_bytes, row_bytes);
            tex->UnlockRect(level);
            return true;
        });
    if (!done) return {};
    return tex;
}

}  // namespace nfsu
