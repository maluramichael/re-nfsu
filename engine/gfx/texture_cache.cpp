#include "gfx/texture_cache.h"

#include <stdexcept>
#include <utility>

#include "core/log.h"

namespace nfsu {

TextureCache::TextureCache(GfxDevice* device) : device_(device) {
    TextureImage white;
    white.width = white.height = 1;
    white.pixels = {0xff, 0xff, 0xff, 0xff};
    fallback_ = create(white);
    if (!fallback_) throw std::runtime_error("Ersatztextur nicht anlegbar");
}

void TextureCache::add(const TextureImage& image) {
    Handle tex = create(image);
    if (!tex) {
        log_line("Textur %s (%ux%u) nicht anlegbar", image.name.c_str(), image.width, image.height);
        return;
    }
    textures_[image.hash] = std::move(tex);
}

void TextureCache::add_all(const std::vector<TextureImage>& images) {
    for (const TextureImage& img : images) add(img);
}

GfxTexture* TextureCache::find(uint32_t hash) const {
    auto it = textures_.find(hash);
    return it != textures_.end() ? it->second.get() : fallback_.get();
}

}  // namespace nfsu
