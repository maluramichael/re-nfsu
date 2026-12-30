#include "frontend/tuning_page.h"

#include <cstdio>

#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr int kRows = 9;
constexpr int kUniqueLevel = 4;  // field "U" of the Junkman
}  // namespace

uint32_t upgrade_blurb_hash(int path, int level) {
    if (level <= 0) return string_hash("MOD_DESC_STOCK");
    static constexpr const char* kKeys[kUpgradePaths] = {
        "MOD_DESC_WEIGHT_%d", "MOD_DESC_SUSP_%d",    "MOD_DESC_ENG_EXHAUST_%d",
        "MOD_DESC_TURBO_%d",  "MOD_DESC_NITROUS_%d", "MOD_DESC_ECU_FUEL_%d",
        "MOD_DESC_TRANS_%d",  "MOD_DESC_TIRES_%d",   "MOD_DESC_BRAKE_%d",
    };
    if (path < 0 || path >= kUpgradePaths) return 0;
    char key[48];
    std::snprintf(key, sizeof(key), kKeys[path], level);
    return string_hash(key);
}

int TuningPage::path() const {
    return kTuningPath[row_];
}

void TuningPage::open(const PackagePlayer& player, const LanguageTable& language) {
    installed_ = language_text(language, 0xed56be1f, u"INSTALLED");
    stock_ = language_text(language, 0x03b83203, u"STOCK");
    for (int i = 0; i < kRows; ++i) {
        const int o = find_named(player, "Upgrade_" + std::to_string(i + 1));
        if (o >= 0)
            labels_[size_t(i)] = object_text(player.package().objects[size_t(o)], player.state(size_t(o)), &language);
    }
}

void TuningPage::move_row(int step, const FittedLevels& fitted) {
    row_ = (row_ + kRows + step) % kRows;
    level_ = fitted[size_t(path())];
}

void TuningPage::look_at(int row, int level) {
    row_ = row;
    level_ = level;
}

std::optional<uint32_t> TuningPage::refusal(const FittedLevels& fitted, bool career_finished) const {
    const int now = fitted[size_t(path())];
    if (level_ == now) return refusal_text::kInstalled;
    if (level_ == 0 || career_finished || level_ == now + 1) return std::nullopt;
    // An oddity of the original: it says the same about a level below the fitted one, only stock leads down.
    return level_ == 3 ? refusal_text::kNeedsLevel2 : refusal_text::kNeedsLevel1;
}

void TuningPage::show(PackagePlayer& player, const FittedLevels& fitted) const {
    for (const char* n : {"INSTALLED", "OWNED", "NOT_OWNED"}) hide_prefixed(player, n);
    for (int i = 0; i < kRows; ++i) {
        const bool selected = i == row_;
        const int now = fitted[size_t(kTuningPath[i])];
        const int shown = selected ? level_ : now;
        const std::string row = std::to_string(i + 1);
        set_named_text(player, "Upgrade_" + row, (selected ? u"> " : u"") + labels_[size_t(i)]);
        if (selected) {
            const std::u16string name = level_ == 0 ? stock_ : widen("LV " + std::to_string(level_));
            set_named_text(player, "PerfStatsTitle", level_ == now ? name + u"  " + installed_ : name);
        }
        // Fields Upgrade_<level>_<row>: only the one of the level shown.
        for (int l = 0; l <= kUniqueLevel; ++l)
            show_named(player, "Upgrade_" + std::to_string(l) + "_" + row, l == shown);
    }
    // On the performance tuner package (MU_GaragePerformanceTuner.fng) the description of the looked-at level.
    if (const int blurb = find_named(player, "UpgradeBlurb"); blurb >= 0)
        player.set_label(blurb, upgrade_blurb_hash(path(), level_));
}

}  // namespace nfsu::frontend
