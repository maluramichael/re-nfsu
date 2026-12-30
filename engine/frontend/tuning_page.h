#pragma once
// The performance levels of a car outside the career, on MU_PerformanceStats.fng: the row and the level looked at, and
// the brands of that level (brand_page.h). It only shows, FrontEndFlow::fit_part fits the part.
#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "frontend/brand_page.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu::frontend {

constexpr const char* kTuning = "MU_PerformanceStats.fng";  // also the page of the career shop
using FittedLevels = std::array<int, 11>;                   // per path of UpgradeSpec

// Language hash of the blurb of a performance level (GaragePerfTuner::RedrawHeading 0x50ada0):
// MOD_DESC_STOCK for stock, else MOD_DESC_<PATH>_<level>.
uint32_t upgrade_blurb_hash(int path, int level);

class TuningPage {
public:
    // The names of the paths, from the package before show() changes them.
    void open(const PackagePlayer& player, const LanguageTable& language);
    void move_row(int step, const FittedLevels& fitted);  // goes to the fitted level, also with step 0
    void look_at(int row, int level);
    void show(PackagePlayer& player, const FittedLevels& fitted) const;
    int row() const { return row_; }
    int path() const;  // of UpgradeSpec
    int level() const { return level_; }
    // Message for a level that the pages of CUSTOMIZE RIDE do not fit: the fitted one, and before the finale of the
    // career every level but stock and the next one (Speed.exe 1.4, 0x50b2d0, 0x50aac0).
    std::optional<uint32_t> refusal(const FittedLevels& fitted, bool career_finished) const;

    BrandPage& brands() { return brands_; }

private:
    BrandPage brands_;
    int row_ = 0;
    int level_ = 0;
    std::array<std::u16string, 9> labels_{};
    std::u16string installed_, stock_;
};

}  // namespace nfsu::frontend
