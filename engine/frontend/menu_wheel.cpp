#include "frontend/menu_wheel.h"

#include "game/force_feedback.h"

namespace nfsu::frontend {

void MenuWheel::update(bool on) {
    if (!on) {
        device_.reset();
        return;
    }
    if (!device_) device_ = open_();
    ActionState unused;
    device_->poll(unused);  // finds a wheel plugged in later, the menu itself takes no commands from it
    device_->feedback(ForceFeedback::parked());
}

}  // namespace nfsu::frontend
