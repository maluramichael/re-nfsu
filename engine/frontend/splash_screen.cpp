#include "frontend/splash_screen.h"

#include "frontend/feng_text.h"

namespace nfsu::frontend {

void SplashScreen::open(PackagePlayer& page, Screen next) {
    hide_named(page, "LicenseBlurb");
    set_named_text(page, "VERSION_DATA", std::string("1.4.0"));  // "%d.%d.%d" with the version of the exe (0x449f20)
    page.set_focus(find_named(page, "mouse_button"));            // covers the whole page
    shown_ms_ = 0;
    next_ = next;
}

bool SplashScreen::update(double dt_ms) {
    shown_ms_ += dt_ms;
    if (shown_ms_ <= kWaitMs) return false;
    shown_ms_ = kLockedMs;
    return true;
}

}  // namespace nfsu::frontend
