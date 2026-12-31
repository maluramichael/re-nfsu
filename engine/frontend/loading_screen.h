#pragma once
// The loading page (PC_Loading.fng, Speed.exe 1.4, screen 0x4dd290): the logo, the bar, and before a race a tip with
// its picture. The bar knows no progress: a script of the package moves it through four places in 1.6 seconds, over and
// over. The list of actions in the package is never seen, its scripts keep it at an alpha of 1 of 255.
#include <memory>
#include <string>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/loading_tips.h"
#include "frontend/page_assets.h"

namespace nfsu::frontend {

class LoadingScreen {
public:
    // Throws if the package or a file is missing.
    LoadingScreen(const std::string& data_dir, const std::string& language);
    LoadingScreen(const LoadingScreen&) = delete;  // player_ points into package_
    LoadingScreen& operator=(const LoadingScreen&) = delete;
    LoadingScreen(LoadingScreen&&) = delete;
    LoadingScreen& operator=(LoadingScreen&&) = delete;
    ~LoadingScreen() = default;

    // Begins anew with this tip (nullptr: none) and goes on to the moment at which everything has appeared.
    void show(const LoadingTipPage* tip);

    const PackagePlayer& player() const { return *player_; }
    const std::vector<Font>& fonts() const { return assets_.fonts; }
    const LanguageTable& language() const { return assets_.language; }
    // The pictures of the page and of all tips.
    const std::vector<TextureImage>& images() const { return assets_.images; }

private:
    FengPackage package_;
    PageAssets assets_;
    std::unique_ptr<PackagePlayer> player_;
};

}  // namespace nfsu::frontend
