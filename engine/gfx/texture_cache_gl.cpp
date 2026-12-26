#include "gfx/texture_cache.h"

#include <cstring>
#include <stdexcept>

#include "core/log.h"
#include "gfx/native_render.h"

namespace nfsu {
namespace {

bool is_block_format(PixelFormat f) {
    return f == PixelFormat::DXT1 || f == PixelFormat::DXT3 || f == PixelFormat::DXT5;
}

render::Format to_native(PixelFormat f) {
    switch (f) {
        case PixelFormat::DXT1:
            return render::Format::DXT1;
        case PixelFormat::DXT3:
            return render::Format::DXT3;
        case PixelFormat::DXT5:
            return render::Format::DXT5;
        case PixelFormat::X8R8G8B8:
            return render::Format::BGRX8;
        default:
            return render::Format::BGRA8;
    }
}

std::unique_ptr<render::Texture> create_texture(render::Device* device, const TextureImage& img) {
    render::TextureDesc desc;
    desc.width = img.width;
    desc.height = img.height;
    desc.mip_levels = img.mip_count ? img.mip_count : 1;
    desc.format = to_native(img.format);
    auto tex = device->create_texture(desc);
    if (!tex) return {};

    const bool block = is_block_format(img.format);
    size_t src = 0;
    uint32_t w = img.width, h = img.height;
    for (uint32_t level = 0; level < desc.mip_levels; ++level) {
        const size_t level_bytes = mip_level_bytes(img.format, w, h);
        const uint32_t rows = block ? (h + 3) / 4 : h;
        const size_t row_bytes = level_bytes / rows;
        render::TextureData data = tex->lock(level);
        if (!data.bits) return {};
        for (uint32_t y = 0; y < rows; ++y)
            std::memcpy(static_cast<uint8_t*>(data.bits) + size_t(y) * size_t(data.pitch),
                        img.pixels.data() + src + y * row_bytes, row_bytes);
        tex->unlock(level);
        src += level_bytes;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return tex;
}
}  // namespace

TextureCache::TextureCache(GfxDevice* device) : device_(device) {
    TextureImage white;
    white.width = white.height = 1;
    white.pixels = {0xff, 0xff, 0xff, 0xff};
    fallback_ = create_texture(device_, white);
    if (!fallback_) throw std::runtime_error("Ersatztextur nicht anlegbar");
}

void TextureCache::add(const TextureImage& image) {
    std::unique_ptr<render::Texture> tex = create_texture(device_, image);
    if (!tex) {
        log_line("Textur %s (%ux%u) nicht anlegbar", image.name.c_str(), image.width, image.height);
        return;
    }
    textures_[image.hash] = std::move(tex);
}

}  // namespace nfsu
