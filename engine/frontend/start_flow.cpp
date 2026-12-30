// The title page in the flow of the menus, on the start with the intro only.
#include "frontend/front_end_flow.h"

namespace nfsu::frontend {

void FrontEndFlow::open_splash() {
    const Screen next = screen_;  // USER PROFILE, or the main menu without profiles
    show(Screen::Splash);
    splash_.open(*player_, next);
}

void FrontEndFlow::press_splash(MenuKey key) {
    if (key != MenuKey::Accept || splash_.locked()) return;
    cue_key(UiSound::Select);  // FE_SOUND_MENU_START, the same id as Select (0x4ccd42)
    show(splash_.next());
}

}  // namespace nfsu::frontend
