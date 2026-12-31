#pragma once
// What a page needs that is shown without the menu around it (the notice of the intro, the loading page): the texts of
// the language, the fonts, and only the pictures of this page.
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "frontend/feng_package.h"
#include "frontend/font.h"
#include "frontend/language.h"

namespace nfsu::frontend {

struct PageAssets {
    LanguageTable language;
    std::vector<Font> fonts;
    std::vector<TextureImage> images;
};

// globalb is Global/GLOBALB.BUN. Throws if the language file or GLOBALA.BUN is missing.
PageAssets load_page_assets(const std::string& data_dir, const std::string& language, const ChunkFile& globalb,
                            const FengPackage& page);

}  // namespace nfsu::frontend
