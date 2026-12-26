#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "assets/texture_pack.h"
#include "gfx/gfx_device.h"
#if NFSU_D3D9
#include "gfx/com_ptr.h"
#else
#include <memory>
#endif

namespace nfsu {

// Platzhalter für "keine Textur", Record in GLOBALB (string_hash("DEFAULTALPHA"), statisch gesetzt bei 0x689af0
// nach [0x78a4d0]). Solid_ResolveTextures 0x53f9b0 sucht jeden Textur-Hash mit Texture_FindByHash 0x5461c0(h, 1, 0),
// das für Unbekanntes diesen Record liefert ([0x735514], gemerkt bei 0x5459aa). Solid_QueueGroups 0x40c910 reiht
// Gruppen mit ihm nicht ein (0x40ca03..0x40ca0c: cmp [Record +0x24], [0x78a4d0]; je): nichts davon ist zu sehen.
// Das gilt für Welt, Autos und Frontend. Namen: Caliko06 census/names_assets.tsv (0x545900), names_carfx.tsv
// (0x40c910).
constexpr uint32_t kDefaultAlphaHash = 0x66994f4a;

inline bool is_block_format(PixelFormat f) {
    return f == PixelFormat::DXT1 || f == PixelFormat::DXT3 || f == PixelFormat::DXT5;
}

// Calls upload(level, rows_of_pixels, row_bytes, rows) for each of the mip levels of the image (DXT: a row is a row of
// blocks). false as soon as upload returns false.
template <class Upload>
bool for_each_mip(const TextureImage& img, uint32_t levels, Upload upload) {
    const bool block = is_block_format(img.format);
    size_t src = 0;
    uint32_t w = img.width, h = img.height;
    for (uint32_t level = 0; level < levels; ++level) {
        const size_t level_bytes = mip_level_bytes(img.format, w, h);
        const uint32_t rows = block ? (h + 3) / 4 : h;
        if (!upload(level, img.pixels.data() + src, level_bytes / rows, rows)) return false;
        src += level_bytes;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return true;
}

// Texturen nach Namens-Hash. Unbekannte Hashes liefern eine weiße Ersatztextur (für Oberflächen und HUD, die
// damit rechnen); Meshgruppen fragen vorher drawable().
class TextureCache {
public:
    explicit TextureCache(GfxDevice* device);

    void add(const TextureImage& image);
    void add_all(const std::vector<TextureImage>& images);

    GfxTexture* find(uint32_t hash) const;
    bool contains(uint32_t hash) const { return textures_.count(hash) != 0; }
    // false: eine Meshgruppe mit diesem Hash zeichnet das Spiel nicht (siehe kDefaultAlphaHash).
    bool drawable(uint32_t hash) const { return hash != kDefaultAlphaHash && contains(hash); }
    size_t size() const { return textures_.size(); }

private:
#if NFSU_D3D9
    using Handle = ComPtr<IDirect3DTexture9>;
#else
    using Handle = std::unique_ptr<render::Texture>;
#endif
    // Uploads the picture; empty if the device cannot create it. One per backend.
    Handle create(const TextureImage& image) const;

    GfxDevice* device_;
    std::unordered_map<uint32_t, Handle> textures_;
    Handle fallback_;
};

}  // namespace nfsu
