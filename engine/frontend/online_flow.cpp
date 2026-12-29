// PLAY ONLINE inside the menu flow: which page follows, windows and the car (online_screens.h fills the pages).
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"

namespace nfsu::frontend {

void FrontEndFlow::open_online() {
    show(Screen::OnlineMenu);
}

void FrontEndFlow::online_failed(uint32_t message) {
    if (screen_ == Screen::OnlineRoom) show(online_.before_room());
    open_dialog(message);
}

void FrontEndFlow::press_online(MenuKey key) {
    online_result(online_.press(screen_, key, *player_));
}

void FrontEndFlow::online_result(const OnlineScreens::Outcome& outcome) {
    if (outcome.next == Screen::CarSelect && cars_.empty()) return;
    online_car_ = outcome.next == Screen::CarSelect;
    if (outcome.next) show(*outcome.next);
    if (outcome.message != 0) open_dialog(outcome.message);
    if (!outcome.notice.empty()) {
        open_dialog(0);
        if (dialog_) dialog_->set_text(find_named(*dialog_, "message_blurb"), outcome.notice);
    }
}

}  // namespace nfsu::frontend
