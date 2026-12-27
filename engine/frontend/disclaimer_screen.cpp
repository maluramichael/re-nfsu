#include "frontend/disclaimer_screen.h"

#include <set>
#include <stdexcept>
#include <utility>

#include "assets/chunk.h"
#include "core/file.h"

namespace nfsu::frontend {
namespace {
constexpr const char* kPackage = "LS_Disclaimer_PC.fng";
}  // namespace

DisclaimerScreen::DisclaimerScreen(const std::string& data_dir, const std::string& language) {
    auto open = [&](const std::string& name) { return ChunkFile::load(path_join(data_dir, name)); };
    const std::vector<FengPackage> packages = load_feng_packages(open("FrontEnd\\FrontB.lzc"));
    const FengPackage* package = find_package(packages, kPackage);
    if (!package) throw std::runtime_error(std::string(kPackage) + " is missing in FrontB.lzc");
    package_ = *package;

    const ChunkFile texts = open("Languages\\" + language + ".bin");
    const ChunkFile globala = open("Global\\GLOBALA.BUN");
    language_ = LanguageTable::load(texts);
    fonts_ = load_fonts(texts);
    for (Font& f : load_fonts(globala)) fonts_.push_back(std::move(f));

    std::set<uint32_t> wanted;
    for (const Resource& r : package_.resources) {
        wanted.insert(r.name_hash);
        if (const Font* font = find_font(fonts_, r.name_hash)) wanted.insert(font->texture_hash);
    }
    const ChunkFile language_textures = open("Languages\\LanguageTextures.bin"), globalb = open("Global\\GLOBALB.BUN");
    for (const ChunkFile* file : {&globala, &language_textures, &globalb})
        for (TextureImage& image : load_texture_packs(*file))
            if (wanted.count(image.hash)) images_.push_back(std::move(image));

    player_ = std::make_unique<PackagePlayer>(package_);
}

void DisclaimerScreen::update(double seconds) {
    shown_ += seconds;
    player_->update(float(seconds * 1000));
}

}  // namespace nfsu::frontend
