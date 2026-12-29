#include "frontend/career_shop.h"

#include <algorithm>

#include "core/log.h"
#include "frontend/feng_renderer.h"
#include "frontend/feng_text.h"
#include "frontend/tuning_rows.h"
#include "game/career.h"

namespace nfsu::frontend {
namespace {
constexpr uint32_t kAlreadyInstalled = 0x368294c0;  // "That part is already installed."
constexpr uint32_t kNoMoney = 0x2c0344a3;           // "Your bankroll is too low to buy this part"
constexpr uint32_t kNeedsLevel1 = 0xe82e5ffb;       // "You must install level 1 upgrade before ..."
constexpr uint32_t kNeedsLevel2 = 0xe82e5ffc;       // the same for level 2 before level 3
}  // namespace

int CareerShop::path() const {
    return kTuningPath[row_];
}

void CareerShop::open(Career& career, PackagePlayer& player, PackagePlayer* garage, const LanguageTable& language) {
    career_ = &career;
    row_ = 0;
    level_ = career.levels()[size_t(path())];
    // The words the table of the game has; LOCKED and OWNED are our own and stay English.
    installed_ = language_text(language, 0xed56be1f, u"INSTALLED");
    stock_ = language_text(language, 0x03b83203, u"STOCK");
    bank_ = bank_format(language);
    for (int i = 0; i < 9; ++i) {
        const int o = find_named(player, "Upgrade_" + std::to_string(i + 1));
        if (o >= 0)
            labels_[size_t(i)] = object_text(player.package().objects[size_t(o)], player.state(size_t(o)), &language);
    }
    show(player, garage);
}

void CareerShop::move_row(int step) {
    if (!career_ || step == 0) return;
    row_ = (row_ + 9 + (step < 0 ? -1 : 1)) % 9;
    level_ = career_->levels()[size_t(path())];
}

void CareerShop::move_level(int step) {
    level_ = std::clamp(level_ + step, 0, kUpgradeLevels);
}

void CareerShop::look_at(int row, int level) {
    if (!career_) return;
    row_ = std::clamp(row, 0, 8);
    level_ = std::clamp(level, 0, kUpgradeLevels);
}

bool CareerShop::locked() const {
    return !career_ || !career_->upgrade_unlocked(path(), level_);
}

std::optional<uint32_t> CareerShop::refusal() const {
    if (locked()) return std::nullopt;
    if (level_ == career_->levels()[size_t(path())]) return kAlreadyInstalled;
    switch (career_->check_upgrade(path(), level_)) {
        case Purchase::NoMoney:
            return kNoMoney;
        case Purchase::LevelMissing:
            return level_ == 3 ? kNeedsLevel2 : kNeedsLevel1;
        case Purchase::Bought:
        case Purchase::Installed:
        case Purchase::Locked:
            break;
    }
    return std::nullopt;
}

bool CareerShop::owned() const {
    return career_ && career_->upgrade_bought(path(), level_);
}

bool CareerShop::accept(int brand) {
    if (!career_) return false;
    const int before = career_->levels()[size_t(path())];
    const Purchase r = career_->buy_upgrade(path(), level_, brand);
    log_line("Frontend: part path %d level %d: %s, cash %.0f", path(), level_,
             r == Purchase::Bought      ? "bought"
             : r == Purchase::Installed ? "installed"
                                        : "refused",
             career_->cash());
    return r == Purchase::Bought || (r == Purchase::Installed && before != level_);
}

std::u16string CareerShop::level_state() const {
    const int p = path();
    if (!career_->upgrade_unlocked(p, level_)) return u"LOCKED";
    if (level_ == career_->levels()[size_t(p)]) return installed_;
    if (career_->upgrade_bought(p, level_)) return u"OWNED";
    return money(career_->upgrade_price(p, level_));
}

void CareerShop::show(PackagePlayer& player, PackagePlayer* garage) {
    if (!career_) return;
    for (const char* n : {"INSTALLED", "OWNED", "NOT_OWNED"}) hide_prefixed(player, n);
    for (int i = 0; i < 9; ++i) {
        const int p = kTuningPath[i];
        const bool selected = i == row_;
        const int shown = selected ? level_ : career_->levels()[size_t(p)];
        set_named_text(player, "Upgrade_" + std::to_string(i + 1), (selected ? u"> " : u"") + labels_[size_t(i)]);
        if (selected) {
            // Zustand der gewählten Stufe in der Kopfzeile, das Geld auf der Garage. Längere Texte bricht das
            // Paket um.
            const std::u16string name = level_ == 0 ? stock_ : widen("LV " + std::to_string(level_));
            set_named_text(player, "PerfStatsTitle", name + u"  " + level_state());
        }
        // Stufenfelder Upgrade_<Stufe>_<Zeile> (0 = S): nur das der gezeigten Stufe; 4 = U, das Einzelstück vom
        // Junkman, steht daneben (0x509786).
        for (int l = 0; l <= 4; ++l)
            show_named(player, "Upgrade_" + std::to_string(l) + "_" + std::to_string(i + 1),
                       l == shown || (l == 4 && career_->junkman()[size_t(p)]));
    }
    if (garage) show_bank(*garage, bank_, career_->cash());
}

}  // namespace nfsu::frontend
