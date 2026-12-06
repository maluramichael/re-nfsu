#pragma once
#include <d3d9.h>

#include <cstdint>
#include <unordered_map>
#include <vector>

#include "assets/texture_pack.h"
#include "gfx/com_ptr.h"

namespace nfsu {

// D3D9-Texturen nach Namens-Hash. Unbekannte Hashes liefern eine weiße Ersatztextur.
class TextureCache {
public:
    explicit TextureCache(IDirect3DDevice9* device);

    void add(const TextureImage& image);
    void add_all(const std::vector<TextureImage>& images);

    IDirect3DTexture9* find(uint32_t hash) const;
    bool contains(uint32_t hash) const { return textures_.count(hash) != 0; }
    size_t size() const { return textures_.size(); }

private:
    IDirect3DDevice9* device_;
    std::unordered_map<uint32_t, ComPtr<IDirect3DTexture9>> textures_;
    ComPtr<IDirect3DTexture9> fallback_;
};

}  // namespace nfsu
