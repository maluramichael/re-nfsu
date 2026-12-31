#include "frontend/loading_screen.h"

#include <stdexcept>
#include <utility>

#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr const char* kPackage = "PC_Loading.fng";
// The package brings in the texts of the tip after 1 s, its opening ends at 1.2 s.
constexpr int kSettledMs = 1300;
constexpr int kStepMs = 100;  // a message of a script reaches the others at the end of a step

std::vector<TextureImage> load_tip_pictures(const std::string& data_dir) {
    std::vector<uint32_t> wanted;
    wanted.reserve(kLoadingTips);
    for (size_t i = 0; i < kLoadingTips; ++i) wanted.push_back(string_hash(loading_tip_page(LoadingTip(i)).picture));
    return load_texture_packs(ChunkFile::load(path_join(data_dir, "Global\\DYNTEX.BIN")), &wanted);
}

}  // namespace

LoadingScreen::LoadingScreen(const std::string& data_dir, const std::string& language) {
    const ChunkFile globalb = ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN"));
    const std::vector<FengPackage> packages = load_feng_packages(globalb);
    const FengPackage* package = find_package(packages, kPackage);
    if (!package) throw std::runtime_error(std::string(kPackage) + " is missing in GLOBALB.BUN");
    package_ = *package;
    assets_ = load_page_assets(data_dir, language, globalb, package_);
    for (TextureImage& image : load_tip_pictures(data_dir)) assets_.images.push_back(std::move(image));
    show(nullptr);
}

void LoadingScreen::show(const LoadingTipPage* tip) {
    player_ = std::make_unique<PackagePlayer>(package_);
    const auto object = [&](const char* name) { return package_.find_object(feng_hash(name)); };
    player_->set_visible(object("Game_Tips"), tip != nullptr);  // 0x4dd880, 0x4ddf60
    if (tip) {
        player_->set_texture(object("GAME_TIP_IMAGE"), string_hash(tip->picture));
        player_->set_label(object("DragBlurb_A"), tip->text);
        if (tip->second_text != 0)
            player_->set_label(object("DragBlurb_B"), tip->second_text);
        else
            player_->set_text(object("DragBlurb_B"), u"");  // 0x4de0a4
    }
    for (int ms = 0; ms < kSettledMs; ms += kStepMs) player_->update(float(kStepMs));
}

}  // namespace nfsu::frontend
