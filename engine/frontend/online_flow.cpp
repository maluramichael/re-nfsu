// PLAY ONLINE inside the menu flow: which page follows, windows and the car (online_screens.h fills the pages).
#include <memory>

#include "core/hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"

namespace nfsu::frontend {
namespace {

// The window of the original for everything about playing online (Speed.exe 1.4, 0x4ee3a0). Its text wraps at the
// width from the package ('Sw'), and the screen code writes it into this object (0x4ee4f0).
constexpr const char* kWindow = "MU_Online_OK_Dialog.fng";
constexpr const char* kWindowText = "GenericString_01_DATA";

// nullptr without the package.
std::unique_ptr<PackagePlayer> online_window(const std::vector<FengPackage>& packages, uint32_t message) {
    const FengPackage* p = find_package(packages, kWindow);
    if (!p) return nullptr;
    auto window = std::make_unique<PackagePlayer>(*p);
    window->set_label(find_named(*window, kWindowText), message);
    hide_named(*window, "GenericString_02_DATA");  // only holds the placeholder of the package
    const int button = find_named(*window, "Generic_OK_DATA");
    window->set_label(button, string_hash("OK"));  // the package has a console text the PC never draws
    window->set_focus(button);
    return window;
}

}  // namespace

void FrontEndFlow::open_online() {
    show(Screen::OnlineMenu);
}

void FrontEndFlow::online_failed(uint32_t message) {
    if (screen_ == Screen::OnlineRoom) show(online_.before_room());
    dialog_ = online_window(packages_, message);
    sounds_.push_back(UiSound::Dialog);
}

void FrontEndFlow::press_online(MenuKey key) {
    online_result(online_.press(screen_, key, *player_));
}

void FrontEndFlow::online_result(const OnlineScreens::Outcome& outcome) {
    if (outcome.next == Screen::CarSelect && cars_.empty()) return;
    online_car_ = outcome.next == Screen::CarSelect;
    if (outcome.next) show(*outcome.next);
    if (outcome.message == 0 && outcome.notice.empty()) return;
    dialog_ = online_window(packages_, outcome.message);
    sounds_.push_back(UiSound::Dialog);
    if (dialog_ && !outcome.notice.empty()) dialog_->set_text(find_named(*dialog_, kWindowText), outcome.notice);
}

}  // namespace nfsu::frontend
