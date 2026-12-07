#include "gfx/texture_cache.h"

#include <cstring>
#include <stdexcept>

#include "core/log.h"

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

bool is_block_format(PixelFormat f) {
    return f == PixelFormat::DXT1 || f == PixelFormat::DXT3 || f == PixelFormat::DXT5;
}

ComPtr<IDirect3DTexture9> create_texture(IDirect3DDevice9* device, const TextureImage& img) {
    ComPtr<IDirect3DTexture9> tex;
    if (FAILED(device->CreateTexture(img.width, img.height, img.mip_count, 0, to_d3d(img.format), D3DPOOL_MANAGED,
                                     tex.put(), nullptr)))
        return {};

    const bool block = is_block_format(img.format);
    size_t src = 0;
    uint32_t w = img.width, h = img.height;
    for (uint32_t level = 0; level < img.mip_count; ++level) {
        const size_t level_bytes = mip_level_bytes(img.format, w, h);
        const uint32_t rows = block ? (h + 3) / 4 : h;
        const size_t row_bytes = level_bytes / rows;
        D3DLOCKED_RECT lr;
        if (FAILED(tex->LockRect(level, &lr, nullptr, 0))) return {};
        for (uint32_t y = 0; y < rows; ++y)
            std::memcpy(static_cast<uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch, img.pixels.data() + src + y * row_bytes,
                        row_bytes);
        tex->UnlockRect(level);
        src += level_bytes;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return tex;
}

}  // namespace

TextureCache::TextureCache(IDirect3DDevice9* device) : device_(device) {
    TextureImage white;
    white.width = white.height = 1;
    white.pixels = {0xff, 0xff, 0xff, 0xff};
    fallback_ = create_texture(device_, white);
    if (!fallback_) throw std::runtime_error("Ersatztextur nicht anlegbar");
}

void TextureCache::add(const TextureImage& image) {
    ComPtr<IDirect3DTexture9> tex = create_texture(device_, image);
    if (!tex) {
        log_line("Textur %s (%ux%u) nicht anlegbar", image.name.c_str(), image.width, image.height);
        return;
    }
    textures_[image.hash] = tex;
}

void TextureCache::add_all(const std::vector<TextureImage>& images) {
    for (const TextureImage& img : images) add(img);
}

IDirect3DTexture9* TextureCache::find(uint32_t hash) const {
    auto it = textures_.find(hash);
    return it != textures_.end() ? it->second.get() : fallback_.get();
}

}  // namespace nfsu
