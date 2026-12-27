// What stands around every page of the garage and of the reward screens: name plate, bank and stars of GarageMain.fng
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

// DisplayReputation 0x4b0fd0: Stern i leuchtet ab i Sternen, "Rep_X<i>" markiert den Faktor der Style-Punkte, die zehn
// Balken zeigen den Weg zum nächsten Stern. Gezeigt wird die Wertung mit dem markierten Teil; das Spiel wechselt
// zwischen eingebaut und Vorschau und vergrößert den obersten Stern (beides nicht nachgebaut).
void GarageScreens::show_reputation(PackagePlayer& back) const {
    const float stars = car_reputation(*parts_, career_->prices(), preview());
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
    if (back) {
        // Wertebalken rechnet der Nachbau nicht.
        for (const char* n : {"Acceleration", "TopSpeed", "Handling", "ACCEL_BAR", "TOP_SPEED_BAR", "HANDLING_BAR",
                              "AccelHypo", "TopSpeedHypo", "HandlingHypo", "BACK_BAR"})
            hide_prefixed(*back, n);
        // Rufsterne nur in der Karriere (0x4b0665).
        if (shop_->career_mode())
            show_reputation(*back);
        else
            for (const char* n : {"rep_star", "RepFillMeter", "repBar"}) hide_prefixed(*back, n);
        const std::string& maker = trading() ? offer()->car.maker : shop_->car().maker;
        const std::u16string name = widen(maker.empty() ? car() : maker + " " + car());
        set_named_text(*back, "PlayerName_P1", name);
        show_named(*back, "cashola", shop_->career_mode());
        std::u16string bank = language_text(language, 0x0013c45e, u"Bank: %s");
        if (const size_t slot = bank.find(u"%s"); slot != std::u16string::npos)
            bank.replace(slot, 2, money(int(career_->cash())));
        set_named_text(*back, "cashola", bank);
    }
}

}  // namespace nfsu::frontend
