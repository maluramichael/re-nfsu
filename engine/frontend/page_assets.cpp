#include "frontend/page_assets.h"

#include <cstdint>
#include <utility>

#include "core/file.h"

namespace nfsu::frontend {

PageAssets load_page_assets(const std::string& data_dir, const std::string& language, const ChunkFile& globalb,
                            const FengPackage& page) {
    const auto open = [&](const std::string& name) { return ChunkFile::load(path_join(data_dir, name)); };
    const ChunkFile texts = open("Languages\\" + language + ".bin");
    const ChunkFile globala = open("Global\\GLOBALA.BUN");
    PageAssets assets;
    assets.language = LanguageTable::load(texts);
    assets.fonts = load_fonts(texts);
    for (Font& f : load_fonts(globala)) assets.fonts.push_back(std::move(f));

    std::vector<uint32_t> wanted;
    for (const Resource& r : page.resources) {
        wanted.push_back(r.name_hash);
        if (const Font* font = find_font(assets.fonts, r.name_hash)) wanted.push_back(font->texture_hash);
    }
    const ChunkFile language_textures = open("Languages\\LanguageTextures.bin");
    for (const ChunkFile* file : {&globala, &language_textures, &globalb})
        for (TextureImage& image : load_texture_packs(*file, &wanted)) assets.images.push_back(std::move(image));
    return assets;
}

}  // namespace nfsu::frontend
