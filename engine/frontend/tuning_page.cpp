#include "frontend/tuning_page.h"

#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"

namespace nfsu::frontend {
namespace {
constexpr int kRows = 9;
constexpr int kUniqueLevel = 4;  // field "U" of the Junkman
}  // namespace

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
}

}  // namespace nfsu::frontend
