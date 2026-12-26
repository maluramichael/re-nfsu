#include "fx/effects_renderer.h"

#include <algorithm>
#include <cstddef>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/log.h"
#if NFSU_D3D9
#include "gfx/shader.h"
#endif

namespace nfsu::fx {
namespace {

constexpr size_t kQuadsPerDraw = 300;  // 0x40484b: alle 300 Vierecke ein Aufruf

}  // namespace

EffectsRenderer::EffectsRenderer(GfxDevice* device, const std::string& data_dir) : textures_(device) {
    init_backend(device);
    const std::string global = path_join(data_dir, "Global");
    // Partikeltexturen: das ganze TPK von INGAMEB (Effekte, Funken, Qualm, Feuer).
    const std::string ingame = path_join(global, "INGAMEB.BUN");
    if (file_exists(ingame)) {
        const ChunkFile f = ChunkFile::load(ingame);
        textures_.add_all(load_texture_packs(f));
        for (const TextureMaterial& m : load_texture_materials(f)) materials_[m.hash] = m;
    } else {
        log_line("Effekte: %s fehlt, Partikel ohne Textur", ingame.c_str());
    }
    // Lichtschein: nur die drei Texturen aus GLOBALB (0x6f3ee8).
    const std::string globalb = path_join(global, "GLOBALB.BUN");
    if (file_exists(globalb)) {
        const ChunkFile f = ChunkFile::load(globalb);
        for (const TextureImage& img : load_texture_packs(f))
            if (std::find(kFlareTextureHashes.begin(), kFlareTextureHashes.end(), img.hash) !=
                kFlareTextureHashes.end())
                textures_.add(img);
        for (const TextureMaterial& m : load_texture_materials(f))
            if (std::find(kFlareTextureHashes.begin(), kFlareTextureHashes.end(), m.hash) != kFlareTextureHashes.end())
                materials_[m.hash] = m;
    }
    // Indizes 0,1,2 0,2,3 je Viereck (gemeinsamer Indexpuffer [0x7187b0], Reihenfolge vermutet).
    indices_.reserve(kQuadsPerDraw * 6);
    for (size_t q = 0; q < kQuadsPerDraw; ++q) {
        const uint16_t b = uint16_t(q * 4);
        for (uint16_t i : {uint16_t(0), uint16_t(1), uint16_t(2), uint16_t(0), uint16_t(2), uint16_t(3)})
            indices_.push_back(uint16_t(b + i));
    }
    log_line("Effekte: %u Texturen, %u Texturrecords", unsigned(textures_.size()), unsigned(materials_.size()));
}

EffectsRenderer::~EffectsRenderer() = default;

const TextureMaterial* EffectsRenderer::material(uint32_t hash) const {
    auto it = materials_.find(hash);
    return it != materials_.end() ? &it->second : nullptr;
}

}  // namespace nfsu::fx
