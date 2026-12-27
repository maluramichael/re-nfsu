#pragma once
// The notice between the THX film and the title film (LS_Disclaimer_PC.fng, Speed.exe 1.4, screen 0x4de600). The start
// sequence shows it everywhere but in North America (0x6fa1bc). It stays for seven seconds and takes no key (0x4de880).
#include <memory>
#include <string>
#include <vector>

#include "assets/texture_pack.h"
#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/font.h"
#include "frontend/language.h"

namespace nfsu::frontend {

class DisclaimerScreen {
public:
    static constexpr double kSeconds = 7;  // 0x6b6ad4

    // Throws if the package or the language file is missing.
    DisclaimerScreen(const std::string& data_dir, const std::string& language);
    DisclaimerScreen(const DisclaimerScreen&) = delete;  // player_ points into package_
    DisclaimerScreen& operator=(const DisclaimerScreen&) = delete;
    DisclaimerScreen(DisclaimerScreen&&) = delete;
    DisclaimerScreen& operator=(DisclaimerScreen&&) = delete;
    ~DisclaimerScreen() = default;

    void update(double seconds);
    bool finished() const { return shown_ > kSeconds; }

    const PackagePlayer& player() const { return *player_; }
    const std::vector<Font>& fonts() const { return fonts_; }
    const LanguageTable& language() const { return language_; }
    // Only the pictures and fonts of this page, not those of the whole menu.
    const std::vector<TextureImage>& images() const { return images_; }

private:
    FengPackage package_;
    LanguageTable language_;
    std::vector<Font> fonts_;
    std::vector<TextureImage> images_;
    std::unique_ptr<PackagePlayer> player_;
    double shown_ = 0;
};

}  // namespace nfsu::frontend
