// The bar at the bottom left of the menu pages: which entries the current page shows.
#include "frontend/front_end_flow.h"

namespace nfsu::frontend {
namespace {

constexpr const char* kMenubar = "PC_menubar.fng";

bool has_third_key(Screen screen, MenuCarKind car, const GarageScreens& garage) {
    // Only the player's own cars can be customized (0x4bcb00, 0x4bd147).
    if (screen == Screen::CarSelect) return car == MenuCarKind::Customizable;
    return screen != Screen::Garage || garage.has_extra();
}

}  // namespace

// The third key comes and goes with the selected car or decal, its caption with the colour of the decal.
void FrontEndFlow::update_bar() {
    const bool third_key = has_third_key(screen_, car_kind(), garage_);
    if (!bar_ || bar_->has(BarAction::Extra) != third_key) {
        bar_ = MenuBar::for_screen(find_package(packages_, kMenubar), *player_);
        if (bar_ && !third_key) bar_->hide(BarAction::Extra);
    }
    if (bar_) bar_->offer_decal_colour(garage_.other_decal_colour());
}

}  // namespace nfsu::frontend
