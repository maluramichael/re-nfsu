#include "frontend/brand_page.h"

#include <algorithm>
#include <string>
#include <utility>

#include "frontend/feng_text.h"

namespace nfsu::frontend {

void BrandPage::open(std::vector<PartPackage> packages) {
    packages_ = std::move(packages);
    index_ = 0;
}

void BrandPage::move(int step) {
    if (packages_.empty() || step == 0) return;
    const size_t last = packages_.size() - 1;
    if (step < 0)
        index_ -= index_ > 0 ? 1 : 0;
    else
        index_ = std::min(index_ + 1, last);
}

int BrandPage::brand() const {
    const std::vector<uint8_t> all = brands();
    return all.empty() ? 0 : all.back();
}

std::vector<uint8_t> BrandPage::brands() const {
    return packages_.empty() ? std::vector<uint8_t>() : packages_[index_].brands;
}

void BrandPage::show_arrows(PackagePlayer& bar) const {
    show_named(bar, "Select_arrow_left", index_ > 0);
    show_named(bar, "Select_arrow_right", index_ + 1 < packages_.size());
}

void BrandPage::show(PackagePlayer& page, const LanguageTable& language) const {
    for (const char* n : {"HelpIcon", "font_arial"}) hide_prefixed(page, n);
    if (packages_.empty()) return;
    std::vector<std::string> icons;
    icons.reserve(packages_.size());
    for (size_t i = 0; i < packages_.size(); ++i) icons.push_back("GENERIC_LEVEL" + std::to_string(i + 1));
    show_event_thumbs(page, icons, index_);

    const PartPackage& chosen = packages_[index_];
    set_named_text(page, "PerformanceHeading",
                   language_text(language, 0x492b5951, u"Brand Package") + widen(" " + std::to_string(chosen.number)));
    std::u16string names;
    for (const uint8_t brand : chosen.brands)
        names += language_label(language, "BRAND_" + std::to_string(brand)) + u"^";
    set_named_text(page, "UpgradeBlurb", names);
}

}  // namespace nfsu::frontend
