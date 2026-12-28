// Force feedback in a race: the car of each player drives the motors of their wheel or pad (game/force_feedback.h).
#include "core/background.h"
#include "race_mode.h"

namespace nfsu::app {

void RaceSession::update_feedback(float dt) {
    // Hidden runs must not move the wheel of whoever sits at the machine.
    const bool on = ctx_.settings.options.vibration && !background_mode();
    const bool running = !paused_ && !post_ && sim_->race().state() == RaceState::Running;
    for (size_t p = 0; p < players_; ++p) {
        View& view = views_[p];
        const bool driving = running && !sim_->race().racer(p).finished;
        const FeedbackSignal signal =
            driving ? view.feedback.update(feedback_input(*sim_->racer(p).vehicle), dt) : ForceFeedback::parked();
        view.input.feedback(on ? signal : FeedbackSignal{});
    }
}

}  // namespace nfsu::app
