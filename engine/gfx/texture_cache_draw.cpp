#include "gfx/texture_cache.h"

#include <cstring>

#include "gfx/draw_helpers.h"

namespace nfsu {
namespace {

render::Format render_format(PixelFormat f) {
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

}  // namespace

TextureCache::Handle TextureCache::create(const TextureImage& img) const {
    render::TextureDesc desc;
    desc.width = img.width;
    desc.height = img.height;
    desc.mip_levels = img.mip_count ? img.mip_count : 1;
    desc.format = render_format(img.format);
    auto tex = device_->create_texture(desc);
    if (!tex) return {};

    const bool done =
        for_each_mip(img, desc.mip_levels, [&](uint32_t level, const uint8_t* pixels, size_t row_bytes, uint32_t rows) {
            const render::TextureData data = tex->lock(level);
            if (!data.bits) return false;
            for (uint32_t y = 0; y < rows; ++y)
                std::memcpy(static_cast<uint8_t*>(data.bits) + size_t(y) * size_t(data.pitch), pixels + y * row_bytes,
                            row_bytes);
            tex->unlock(level);
            return true;
        });
    if (!done) return {};
    return tex;
}

}  // namespace nfsu
