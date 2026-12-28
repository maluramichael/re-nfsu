// What stands around every page of the garage and of the reward screens: bank and stars of GarageMain.fng
// and the bar MU_HorizontalBrowserBack.fng.
#include <string>

#include "assets/car_parts.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/garage_screens.h"
#include "game/car_reputation.h"
#include "game/career.h"

namespace nfsu::frontend {

// DisplayReputation 0x4b0fd0, in every mode: star i is lit from i stars on, "Rep_X<i>" marks the factor for the style
// points, the ten fields show the way to the next star. The rating includes the part looked at; the original switches
// between installed and preview and enlarges the highest star (neither is rebuilt).
void GarageScreens::show_reputation(PackagePlayer& back, const CarPartChoices& choices,
                                    const std::vector<UpgradePrice>& prices) const {
    const float stars = parts_ ? car_reputation(*parts_, prices, choices) : 0.0f;
    const auto paint = [&](const std::string& name, bool lit) {
        const int o = find_named(back, name);
        if (o < 0) return;
        if (lit)
            back.set_color(o, 0xb7, 0xbf, 0x00);
        else
            back.set_color(o, 0x00, 0x80, 0xc0);
    };
    for (int i = 1; i <= 5; ++i) {
        paint("rep_star_" + std::to_string(i), stars >= float(i));
        paint("Rep_X" + std::to_string(i), stars >= float(i) && stars < float(i + 1));
    }
    const float fraction = stars < 5.0f ? stars - float(int(stars)) : 0.0f;
    for (int k = 0; k < 10; ++k) paint("RepFillMeter_bar0" + std::to_string(k), fraction >= 0.15f + 0.1f * float(k));
}

void GarageScreens::show_frame(PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) const {
    if (!shop_) return;
    if (bar)
        for (const char* n : {"UpgradeLevelIcon", "Unlocked_Icon"}) hide_prefixed(*bar, n);
    if (back && shop_->career_mode()) show_bank(*back, bank_format(language), career_->cash());
}

}  // namespace nfsu::frontend
