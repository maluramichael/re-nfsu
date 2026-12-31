#include "frontend/disclaimer_screen.h"

#include <stdexcept>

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

    assets_ = load_page_assets(data_dir, language, open("Global\\GLOBALB.BUN"), package_);
    player_ = std::make_unique<PackagePlayer>(package_);
}

void DisclaimerScreen::update(double seconds) {
    shown_ += seconds;
    player_->update(float(seconds * 1000));
}

}  // namespace nfsu::frontend
