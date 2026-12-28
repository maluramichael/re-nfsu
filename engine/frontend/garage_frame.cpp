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

namespace {

constexpr float kStarPicture = 32;                         // REP_STAR, width and height
constexpr float kStarScale = 0.75f, kTopStarScale = 0.9f;  // 0x4b1268, 0x4b123e

void light(PackagePlayer& back, int object, bool lit) {
    if (lit)
        back.set_color(object, 0xb7, 0xbf, 0x00);
    else
        back.set_color(object, 0x00, 0x80, 0xc0);
}

void resize(PackagePlayer& back, int object, float size) {
    if (object < 0) return;
    const ObjectData& d = back.state(size_t(object)).data;
    back.place(object, d.f(data_offset::Position), d.f(data_offset::Position + 1), size, size,
               int(d.d[data_offset::Color + 3]));
}

}  // namespace

// DisplayReputation 0x4b0fd0, in every mode: star i is lit from i stars on, the highest one and its factor "Rep_X<i>"
// are larger, the ten fields show the way to the next star. The rating includes the part looked at; the original
// switches between installed and preview (not rebuilt).
void GarageScreens::show_reputation(PackagePlayer& back, const CarPartChoices& choices,
                                    const std::vector<UpgradePrice>& prices) const {
    const float stars = parts_ ? car_reputation(*parts_, prices, choices) : 0.0f;
    for (int i = 1; i <= 5; ++i) {
        const int star = find_named(back, "rep_star_" + std::to_string(i));
        const int factor = find_named(back, "Rep_X" + std::to_string(i));
        const bool top = stars >= float(i) && stars < float(i + 1);
        const float scale = top ? kTopStarScale : kStarScale;
        light(back, star, stars >= float(i));
        light(back, factor, top);
        resize(back, star, scale * kStarPicture);
        resize(back, factor, scale);
    }
    const float fraction = stars < 5.0f ? stars - float(int(stars)) : 0.0f;
    for (int k = 0; k < 10; ++k)
        light(back, find_named(back, "RepFillMeter_bar0" + std::to_string(k)), fraction >= 0.15f + 0.1f * float(k));
}

void GarageScreens::show_frame(PackagePlayer* bar, PackagePlayer* back, const LanguageTable& language) const {
    if (!shop_) return;
    if (bar)
        for (const char* n : {"UpgradeLevelIcon", "Unlocked_Icon"}) hide_prefixed(*bar, n);
    if (back && shop_->career_mode()) show_bank(*back, bank_format(language), career_->cash());
}

}  // namespace nfsu::frontend
