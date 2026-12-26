#include "gfx/texture_cache.h"

namespace nfsu {

void TextureCache::add_all(const std::vector<TextureImage>& images) {
    for (const TextureImage& img : images) add(img);
}

GfxTexture* TextureCache::find(uint32_t hash) const {
    auto it = textures_.find(hash);
    return it != textures_.end() ? it->second.get() : fallback_.get();
}

}  // namespace nfsu
